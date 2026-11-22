#include <cybinarylab/hex.hpp>

#include "detail.hpp"

#include <functional>
#include <unordered_map>

namespace cybinarylab {
namespace {

using namespace detail;

class Reader {
public:
    Reader(const ByteSource& source, Range range, std::size_t capacity)
        : source_(source), range_(range), buffer_(static_cast<std::size_t>(std::min<Offset>(range.length, capacity))) {}

    std::span<const std::uint8_t> view(Offset offset, std::size_t length) {
        if (length == 0) return {};
        const Range requested{offset, length};
        require(range_.contains(requested) && length <= buffer_.size(),
            ErrorCode::invalid_argument, "Diff window exceeds its input");
        if (!cached_.contains(requested)) {
            const auto amount = static_cast<std::size_t>(
                std::min<Offset>(buffer_.size(), range_.offset + range_.length - offset));
            source_.read(offset, std::span(buffer_).first(amount));
            cached_ = {offset, amount};
        }
        return std::span(buffer_).subspan(static_cast<std::size_t>(offset - cached_.offset), length);
    }

private:
    const ByteSource& source_;
    Range range_;
    Bytes buffer_;
    Range cached_;
};

struct Position {
    Offset left{};
    Offset right{};
};

template<class Predicate>
Offset prefix(Reader& left, Reader& right, Position start, Position end, Predicate match, std::stop_token stop) {
    const auto length = std::min(end.left - start.left, end.right - start.right);
    Offset compared = 0;
    while (compared < length) {
        check_stop(stop);
        const auto count = static_cast<std::size_t>(std::min<Offset>(block_size, length - compared));
        const auto a = left.view(start.left + compared, count);
        const auto b = right.view(start.right + compared, count);
        const auto mismatch = std::mismatch(a.begin(), a.end(), b.begin(), match).first;
        const auto matched = static_cast<std::size_t>(mismatch - a.begin());
        compared += matched;
        if (matched != count) break;
    }
    return compared;
}

Offset suffix(Reader& left, Reader& right, Position start, Position end, std::stop_token stop) {
    const auto length = std::min(end.left - start.left, end.right - start.right);
    Offset compared = 0;
    while (compared < length) {
        check_stop(stop);
        const auto count = static_cast<std::size_t>(std::min<Offset>(block_size, length - compared));
        const auto a = left.view(end.left - compared - count, count);
        const auto b = right.view(end.right - compared - count, count);
        const auto mismatch = std::mismatch(a.rbegin(), a.rend(), b.rbegin()).first;
        const auto matched = static_cast<std::size_t>(mismatch - a.rbegin());
        compared += matched;
        if (matched != count) break;
    }
    return compared;
}

constexpr std::uint64_t hash_base = 257;

std::uint64_t initial_hash(std::span<const std::uint8_t> bytes) {
    std::uint64_t hash = 0;
    for (const auto byte : bytes) hash = hash * hash_base + byte;
    return hash;
}

std::optional<Position> alignment(std::span<const std::uint8_t> left, std::span<const std::uint8_t> right,
    std::size_t width, std::stop_token stop) {
    if (left.size() < width || right.size() < width) return std::nullopt;
    const auto left_count = left.size() - width + 1;
    const auto right_count = right.size() - width + 1;
    std::unordered_map<std::uint64_t, std::size_t> seen_left;
    std::unordered_map<std::uint64_t, std::size_t> seen_right;
    auto left_hash = initial_hash(left.first(width));
    auto right_hash = initial_hash(right.first(width));
    std::uint64_t weight = 1;
    for (std::size_t i = 1; i < width; ++i) weight *= hash_base;

    // First minimize the distance searched on either side, then the total skipped
    // bytes. Hashes only propose anchors. Byte comparison confirms each match.
    for (std::size_t i = 0; i < std::max(left_count, right_count); ++i) {
        if ((i & 0xfffu) == 0) check_stop(stop);
        std::optional<Position> candidate;
        const auto consider = [&](std::size_t a, std::size_t b) {
            if ((a != 0 || b != 0)
                && (!candidate || a + b < candidate->left + candidate->right)
                && std::ranges::equal(left.subspan(a, width), right.subspan(b, width))) {
                candidate = Position{a, b};
            }
        };
        if (i < left_count) {
            const auto match = seen_right.find(left_hash);
            if (match != seen_right.end()) consider(i, match->second);
            seen_left.try_emplace(left_hash, i);
            if (i + 1 < left_count) left_hash = (left_hash - left[i] * weight) * hash_base + left[i + width];
        }
        if (i < right_count) {
            const auto match = seen_left.find(right_hash);
            if (match != seen_left.end()) consider(match->second, i);
            seen_right.try_emplace(right_hash, i);
            if (i + 1 < right_count) right_hash = (right_hash - right[i] * weight) * hash_base + right[i + width];
        }
        if (candidate) return candidate;
    }
    return std::nullopt;
}

DiffKind kind(Range left, Range right) {
    if (left.length == 0) return DiffKind::insertion;
    return right.length == 0 ? DiffKind::deletion : DiffKind::replacement;
}

void add_hunk(DiffResult& result, std::size_t limit, Position start, Position length) {
    if (length.left == 0 && length.right == 0) return;
    const Range left{start.left, length.left};
    const Range right{start.right, length.right};
    if (!result.hunks.empty()) {
        auto& previous = result.hunks.back();
        if (previous.left.offset + previous.left.length == left.offset
            && previous.right.offset + previous.right.length == right.offset) {
            previous.left.length += left.length;
            previous.right.length += right.length;
            previous.kind = kind(previous.left, previous.right);
            return;
        }
    }
    if (result.hunks.size() == limit) {
        result.complete = false;
        return;
    }
    result.hunks.push_back({kind(left, right), left, right});
}

} // namespace

DiffResult diff_bytes(const ByteSource& left_source, Range left_range,
    const ByteSource& right_source, Range right_range, DiffOptions options, std::stop_token stop) {
    check_range(left_source, left_range);
    check_range(right_source, right_range);
    check_stop(stop);
    require(options.mode == DiffMode::aligned || options.mode == DiffMode::resynchronize,
        ErrorCode::invalid_argument, "Invalid diff mode");
    const bool resynchronize = options.mode == DiffMode::resynchronize;
    if (resynchronize) {
        require(options.lookahead_bytes > 0 && options.lookahead_bytes <= (1u << 20)
            && options.anchor_bytes > 0 && options.anchor_bytes <= 256,
            ErrorCode::invalid_argument, "Diff requires bounded lookahead and anchor sizes");
    }
    const auto window = resynchronize ? options.lookahead_bytes + options.anchor_bytes : block_size;
    const auto cache_size = std::max(block_size, 2 * window);
    Reader left(left_source, left_range, cache_size);
    Reader right(right_source, right_range, cache_size);
    Position current{left_range.offset, right_range.offset};
    Position end{left_range.offset + left_range.length, right_range.offset + right_range.length};

    const auto leading = prefix(left, right, current, end, std::equal_to<>{}, stop);
    current.left += leading;
    current.right += leading;
    if (resynchronize) {
        const auto trailing = suffix(left, right, current, end, stop);
        end.left -= trailing;
        end.right -= trailing;
    }

    DiffResult result;
    while (result.complete && (current.left < end.left || current.right < end.right)) {
        check_stop(stop);
        const Position remaining{end.left - current.left, end.right - current.right};
        if (remaining.left == 0 || remaining.right == 0) {
            add_hunk(result, options.max_hunks, current, remaining);
            break;
        }
        Position different{};
        if (resynchronize) {
            const auto a = left.view(current.left, static_cast<std::size_t>(std::min<Offset>(remaining.left, window)));
            const auto b = right.view(current.right, static_cast<std::size_t>(std::min<Offset>(remaining.right, window)));
            const auto anchor = alignment(a, b, options.anchor_bytes, stop);
            different = anchor.value_or(Position{
                std::min<Offset>(remaining.left, options.lookahead_bytes),
                std::min<Offset>(remaining.right, options.lookahead_bytes)});
        } else {
            const auto length = prefix(left, right, current, end, std::not_equal_to<>{}, stop);
            different = {length, length};
        }
        add_hunk(result, options.max_hunks, current, different);
        if (!result.complete) break;
        current.left += different.left;
        current.right += different.right;
        const auto equal = prefix(left, right, current, end, std::equal_to<>{}, stop);
        current.left += equal;
        current.right += equal;
    }
    return result;
}

} // namespace cybinarylab
