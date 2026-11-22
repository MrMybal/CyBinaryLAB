#include <cybinarylab/fragments.hpp>

#include "detail.hpp"

#include <ranges>

namespace cybinarylab {
namespace {

using namespace detail;
using namespace std::string_view_literals;

void check_disjoint(const ByteSource& source, std::span<const Range> physical) {
    std::vector<Range> sorted(physical.begin(), physical.end());
    std::ranges::sort(sorted, {}, &Range::offset);
    Offset previous_end = 0;
    for (const auto range : sorted) {
        check_range(source, range);
        require(range.length != 0 && range.offset >= previous_end,
            ErrorCode::invalid_argument, "Fragments must be nonempty and physically disjoint");
        previous_end = range.offset + range.length;
    }
}

void check_options(const FragmentOptions& options) {
    require(options.max_fragments > 0 && options.max_fragments <= 64 && options.max_results > 0
        && options.max_attempts > 0 && options.max_reconstructed_bytes > 0 && options.max_examined_bytes > 0
        && (!options.expected_length || (*options.expected_length > 0
            && *options.expected_length <= options.max_reconstructed_bytes)),
        ErrorCode::invalid_argument, "Invalid fragment search bounds");
}

std::pair<Range, FragmentVerification> verify(
    const FragmentSource& source, FragmentFormat format, const FragmentOptions& options,
    std::stop_token stop) {
    switch (format) {
    case FragmentFormat::png:
        return {inspect_png(source, source.extent(), options.parse, stop).bytes,
            FragmentVerification::checksums};
    case FragmentFormat::zip: {
        const auto archive = inspect_zip(source, source.extent(), options.parse, stop);
        auto remaining = options.max_decoded_zip_bytes;
        auto verification = FragmentVerification::checksums;
        for (const auto& entry : archive.entries) {
            check_stop(stop);
            const bool readable = (entry.flags & 0x2041u) == 0 && (entry.method == 0 || entry.method == 8);
            const bool fits = std::max(entry.uncompressed_size, entry.compressed.length) <= remaining;
            if ((!readable || !fits) && options.allow_structure_only) {
                verification = FragmentVerification::structure;
                continue;
            }
            require(readable, ErrorCode::unsupported, "Cannot verify a ZIP member checksum");
            require(fits, ErrorCode::limit_exceeded, "ZIP checksum verification byte limit exceeded");
            verify_zip_entry(source, entry, remaining, stop);
            remaining -= std::max(entry.uncompressed_size, entry.compressed.length);
        }
        return {archive.bytes, verification};
    }
    case FragmentFormat::bmp:
        return {inspect_bmp(source, source.extent()).bytes, FragmentVerification::structure};
    case FragmentFormat::wav:
        return {inspect_wave(source, source.extent(), options.parse, stop).bytes, FragmentVerification::structure};
    }
    throw Error(ErrorCode::invalid_argument, "Unknown fragment format");
}

FragmentRecovery recover_candidate(
    const FragmentSource& source, FragmentFormat format, const FragmentOptions& options, std::stop_token stop) {
    require(source.size() <= options.max_reconstructed_bytes,
        ErrorCode::limit_exceeded, "Reconstructed byte limit exceeded");
    const auto [bytes, verification] = verify(source, format, options, stop);
    require(!options.expected_length || bytes.length == *options.expected_length,
        ErrorCode::invalid_format, "Reconstructed size differs from the expected size");
    require(verification == FragmentVerification::checksums || options.allow_structure_only,
        ErrorCode::unsupported, "This reconstruction has only structural validation");
    return {format, verification, bytes.length, source.map(bytes), sha256(source, bytes, stop)};
}

std::optional<FragmentFormat> fragment_format(std::span<const std::uint8_t> bytes) {
    if (bytes.size() >= 8 && is(bytes.data(), "\x89PNG\r\n\x1a\n"sv)) return FragmentFormat::png;
    if (bytes.size() >= 4 && (is(bytes.data(), "PK\x03\x04"sv) || is(bytes.data(), "PK\x05\x06"sv)
        || is(bytes.data(), "PK\x06\x06"sv))) return FragmentFormat::zip;
    if (bytes.size() >= 12 && is(bytes.data(), "RIFF") && is(bytes.data() + 8, "WAVE")) return FragmentFormat::wav;
    if (bytes.size() >= 2 && is(bytes.data(), "BM")) return FragmentFormat::bmp;
    return std::nullopt;
}

} // namespace

FragmentSource::FragmentSource(const ByteSource& source, std::span<const Range> extents) : source_(source) {
    check_disjoint(source, extents);
    extents_.reserve(extents.size());
    for (const auto range : extents) {
        extents_.push_back({{size_, range.length}, range});
        // Disjoint ranges sum to at most source.size().
        size_ += range.length;
    }
}

Offset FragmentSource::size() const noexcept { return size_; }

void FragmentSource::read(Offset offset, std::span<std::uint8_t> destination) const {
    check_range(*this, {offset, destination.size()});
    auto extent = std::ranges::upper_bound(extents_, offset, {}, [](const FragmentExtent& part) {
        return part.logical.offset + part.logical.length;
    });
    while (!destination.empty()) {
        const auto local = offset - extent->logical.offset;
        const auto length = static_cast<std::size_t>(
            std::min<Offset>(extent->logical.length - local, destination.size()));
        source_.read(extent->physical.offset + local, destination.first(length));
        destination = destination.subspan(length);
        offset += length;
        ++extent;
    }
}

std::vector<FragmentExtent> FragmentSource::map(Range range) const {
    check_range(*this, range);
    std::vector<FragmentExtent> result;
    if (range.length == 0) return result;
    const auto end = range.offset + range.length;
    const auto first = std::ranges::upper_bound(extents_, range.offset, {}, [](const FragmentExtent& part) {
        return part.logical.offset + part.logical.length;
    });
    for (auto next = first; next != extents_.end(); ++next) {
        const auto& extent = *next;
        if (extent.logical.offset >= end) break;
        const auto start = std::max(range.offset, extent.logical.offset);
        const auto part_end = std::min(end, extent.logical.offset + extent.logical.length);
        if (part_end <= start) continue;
        const auto physical = extent.physical.offset + (start - extent.logical.offset);
        if (!result.empty() && result.back().physical.offset + result.back().physical.length == physical) {
            result.back().physical.length += part_end - start;
            result.back().logical.length += part_end - start;
        } else {
            result.push_back({{start, part_end - start}, {physical, part_end - start}});
        }
    }
    return result;
}

FragmentRecovery validate_fragments(const ByteSource& source, FragmentFormat format,
    std::span<const Range> ordered_extents, const FragmentOptions& options, std::stop_token stop) {
    check_options(options);
    check_stop(stop);
    require(!ordered_extents.empty() && ordered_extents.size() <= options.max_fragments,
        ErrorCode::limit_exceeded, "Ordered layout exceeds the fragment limit");
    const FragmentSource view(source, ordered_extents);
    return recover_candidate(view, format, options, stop);
}

FragmentSearch recover_fragments(const ByteSource& source, FragmentFormat format, Range first,
    std::span<const Range> candidates, const FragmentOptions& options, std::stop_token stop) {
    check_options(options);
    check_stop(stop);
    require(candidates.size() <= options.max_candidates, ErrorCode::limit_exceeded,
        "Too many fragment candidates");
    std::vector<Range> all(candidates.begin(), candidates.end());
    all.push_back(first);
    check_disjoint(source, all);
    all.pop_back();
    if (!options.allow_structure_only && (format == FragmentFormat::bmp || format == FragmentFormat::wav)) {
        throw Error(ErrorCode::unsupported, "BMP and WAV block recovery require allow_structure_only");
    }

    std::ranges::sort(all, {}, &Range::offset);
    std::vector<Range> path{first};
    std::vector<bool> used(all.size());
    FragmentSearch result;
    auto visit = [&](auto&& self, Offset size) -> void {
        check_stop(stop);
        if (!result.complete || size > options.max_reconstructed_bytes) return;
        if (result.attempts == options.max_attempts || size > options.max_examined_bytes - result.examined_bytes) {
            result.complete = false;
            return;
        }
        ++result.attempts;
        result.examined_bytes += size;
        try {
            const FragmentSource view(source, path);
            auto found = recover_candidate(view, format, options, stop);
            const bool duplicate = std::ranges::any_of(result.recoveries, [&](const auto& existing) {
                return existing.extents == found.extents;
            });
            if (!duplicate) {
                if (result.recoveries.size() == options.max_results) {
                    result.complete = false;
                    return;
                }
                result.recoveries.push_back(std::move(found));
            }
            return;
        } catch (const Error& error) {
            switch (error.code()) {
            case ErrorCode::truncated: break;
            case ErrorCode::limit_exceeded:
            case ErrorCode::unsupported:
            case ErrorCode::invalid_format:
            case ErrorCode::integrity:
                if (format != FragmentFormat::zip) return;
                break;
            default: throw;
            }
        }
        if (path.size() == options.max_fragments || (options.expected_length && size >= *options.expected_length)) return;
        for (std::size_t i = 0; i < all.size() && result.complete; ++i) {
            if (used[i] || all[i].length > options.max_reconstructed_bytes - size) continue;
            used[i] = true;
            path.push_back(all[i]);
            self(self, size + all[i].length);
            path.pop_back();
            used[i] = false;
        }
    };
    visit(visit, first.length);
    return result;
}

FragmentHeaders find_fragment_headers(const ByteSource& source, Range area, Offset block_size,
    std::size_t max_blocks, std::stop_token stop) {
    check_range(source, area);
    check_stop(stop);
    require(block_size > 0 && max_blocks > 0, ErrorCode::invalid_argument, "Invalid fragment block geometry");
    FragmentHeaders result;
    std::array<std::uint8_t, 12> prefix{};
    auto offset = area.offset;
    auto remaining = area.length;
    for (std::size_t i = 0; remaining != 0 && i < max_blocks; ++i) {
        check_stop(stop);
        const auto size = std::min(block_size, remaining);
        auto bytes = std::span(prefix).first(static_cast<std::size_t>(std::min<Offset>(prefix.size(), size)));
        source.read(offset, bytes);
        if (const auto format = fragment_format(bytes)) result.hits.push_back({*format, {offset, size}});
        offset += size;
        remaining -= size;
    }
    result.complete = remaining == 0;
    return result;
}

FragmentSearch recover_fragmented_blocks(const ByteSource& source, Range area, FragmentHeader header,
    Offset block_size, const FragmentOptions& options, std::stop_token stop) {
    check_options(options);
    check_range(source, area);
    check_stop(stop);
    require(block_size > 0 && area.contains(header.block) && header.block.length > 0
        && (header.block.offset - area.offset) % block_size == 0
        && header.block.length == std::min(block_size, area.length - (header.block.offset - area.offset)),
        ErrorCode::invalid_argument, "The header must be an aligned block within the search area");
    const auto block_count = 1 + (area.length - 1) / block_size;
    require(block_count - 1 <= options.max_candidates, ErrorCode::limit_exceeded,
        "Block search area exceeds the candidate limit");
    std::vector<Range> candidates;
    candidates.reserve(static_cast<std::size_t>(block_count - 1));
    for (Offset position = 0; position < area.length;) {
        check_stop(stop);
        const auto length = std::min(block_size, area.length - position);
        if (area.offset + position != header.block.offset) candidates.push_back({area.offset + position, length});
        position += length;
    }
    return recover_fragments(source, header.format, header.block, candidates, options, stop);
}

} // namespace cybinarylab
