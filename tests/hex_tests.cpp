#include <cybinarylab/hex.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>

namespace {

using namespace cybinarylab;
using namespace std::string_view_literals;

void check(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

template<class Call>
void expect(ErrorCode code, Call call) {
    try {
        call();
    } catch (const Error& error) {
        if (error.code() == code) return;
        throw;
    }
    throw std::runtime_error("Expected CyBinaryLab error");
}

Bytes bytes(std::string_view text) {
    return {text.begin(), text.end()};
}

class HighOffsetSource final : public ByteSource {
public:
    static constexpr Offset start = (Offset{1} << 32) + 32;
    Offset size() const noexcept override { return start + data_.size(); }
    void read(Offset offset, std::span<std::uint8_t> destination) const override {
        check(Range{start, data_.size()}.contains({offset, destination.size()}), "Read escaped high offset region");
        std::ranges::copy(std::span(data_).subspan(static_cast<std::size_t>(offset - start), destination.size()),
            destination.begin());
    }

private:
    const std::array<std::uint8_t, 6> data_{0, 0x50, 0x4b, 3, 4, 0};
};

void test_search() {
    constexpr auto boundary = 64 * 1024u;
    Bytes input(boundary + 8, 0);
    const Bytes match{0x50, 0x4b, 0x03, 0x14};
    std::ranges::copy(match, input.begin() + 3);
    std::ranges::copy(match, input.begin() + boundary - 1);
    const MemorySource source(input);
    const auto pattern = parse_hex_pattern("50 4?\t???4");
    const auto found = find_hex(source, source.extent(), pattern);
    check(found.complete && found.hits == std::vector<Range>{{3, 4}, {boundary - 1, 4}},
        "Nibble masks and a match across a read boundary");
    const auto limited = find_hex(source, source.extent(), pattern, {.max_hits = 1});
    check(!limited.complete && limited.hits == std::vector<Range>{{3, 4}}, "Search hit limit");
    check(find_hex(source, {3, 3}, pattern).hits.empty(), "Pattern constrained to the requested range");
    const auto any_two = parse_hex_pattern("????");
    const auto overlap = find_hex(source, {3, 4}, any_two);
    check(overlap.hits == std::vector<Range>{{3, 2}, {4, 2}, {5, 2}}, "Overlapping all-wildcard matches");
    const auto repeated = bytes("AAAA");
    const MemorySource same(repeated);
    check(find_hex(same, same.extent(), parse_hex_pattern("41 41")).hits.size() == 3, "Overlapping exact matches");
    const HighOffsetSource sparse;
    check(find_hex(sparse, {HighOffsetSource::start, 6}, parse_hex_pattern("504B0304")).hits
        == std::vector<Range>{{HighOffsetSource::start + 1, 4}}, "Offsets beyond 4 GiB");
    for (auto invalid : {"  ", "5", "5 0", "0x50", "GG"}) {
        expect(ErrorCode::invalid_argument, [&] { (void)parse_hex_pattern(invalid); });
    }
    std::stop_source stop;
    stop.request_stop();
    expect(ErrorCode::cancelled, [&] { (void)find_hex(source, source.extent(), pattern, {}, stop.get_token()); });

    std::mt19937 random(920);
    for (unsigned trial = 0; trial < 500; ++trial) {
        Bytes sample(64);
        for (auto& value : sample) value = static_cast<std::uint8_t>(random() % 16);
        HexPattern terms(1 + random() % 10);
        for (auto& term : terms) {
            term = {static_cast<std::uint8_t>(random() % 16), static_cast<std::uint8_t>(random() % 16)};
        }
        std::vector<Range> expected;
        for (std::size_t i = 0; i + terms.size() <= sample.size(); ++i) {
            bool equal = true;
            for (std::size_t j = 0; j < terms.size(); ++j) {
                equal &= ((sample[i + j] ^ terms[j].value) & terms[j].mask) == 0;
            }
            if (equal) expected.push_back({i, terms.size()});
        }
        const MemorySource view(sample);
        check(find_hex(view, view.extent(), terms).hits == expected, "Masked search matches the exhaustive result");
    }
}

void test_number_inspector() {
    const Bytes numbers{0xff, 0x00, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x80};
    const MemorySource source(numbers);
    const auto little = inspect_integer(source, {0, 3}, ByteOrder::little_endian);
    const auto big = inspect_integer(source, {0, 3}, ByteOrder::big_endian);
    check(little.unsigned_value == 0x8000ff && little.signed_value == -8388353,
        "Little-endian signed non-standard width");
    check(big.unsigned_value == 0xff0080 && big.signed_value == -65408, "Big-endian sign extension");
    check(inspect_integer(source, {5, 8}, ByteOrder::little_endian).signed_value
        == std::numeric_limits<std::int64_t>::min(), "Signed 64-bit minimum");
    expect(ErrorCode::invalid_argument, [&] { (void)inspect_integer(source, {0, 9}, ByteOrder::little_endian); });

    const Bytes real{0, 0, 0xc0, 0x3f, 0x80, 0, 0, 0, 0x7f, 0x80, 0, 0x01,
        0x3f, 0xf8, 0, 0, 0, 0, 0, 0};
    const MemorySource floating(real);
    const auto f32 = inspect_float(floating, {0, 4}, ByteOrder::little_endian);
    check(f32.value == 1.5 && f32.bits == 0x3fc00000, "IEEE 754 binary32");
    const auto negative_zero = inspect_float(floating, {4, 4}, ByteOrder::big_endian);
    check(negative_zero.value == 0 && std::signbit(negative_zero.value), "IEEE 754 signed zero");
    const auto nan = inspect_float(floating, {8, 4}, ByteOrder::big_endian);
    check(std::isnan(nan.value) && nan.bits == 0x7f800001u, "Original bits retained for NaN");
    check(inspect_float(floating, {12, 8}, ByteOrder::big_endian).value == 1.5, "IEEE 754 binary64");
}

void test_text_inspector() {
    const auto ascii = bytes("\x00" "A\xff"sv);
    const MemorySource ascii_source(ascii);
    const auto decoded_ascii = inspect_text(ascii_source, ascii_source.extent(), TextEncoding::ascii);
    check(decoded_ascii.utf8 == "\x00" "A\xef\xbf\xbd"sv
        && decoded_ascii.invalid_sequences == std::vector<Range>{{2, 1}}, "ASCII retains NUL and records invalid bytes");

    const auto utf8 = bytes("_\xf0\x9f\x98\x80\xe2\x82" "Z\xed\xa0\x80"sv);
    const MemorySource utf8_source(utf8);
    const auto decoded_utf8 = inspect_text(utf8_source, {1, utf8.size() - 1}, TextEncoding::utf8);
    check(decoded_utf8.utf8 == "\xf0\x9f\x98\x80\xef\xbf\xbd" "Z\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd"sv
        && decoded_utf8.invalid_sequences == std::vector<Range>{{5, 2}, {8, 1}, {9, 1}, {10, 1}},
        "UTF-8 replacement follows maximal subsequences and reports source offsets");
    const Bytes le{0x3d, 0xd8, 0, 0xde, 0, 0xd8, 'A', 0, 0xca};
    const MemorySource utf16_le(le);
    const auto decoded_le = inspect_text(utf16_le, utf16_le.extent(), TextEncoding::utf16_le);
    check(decoded_le.utf8 == "\xf0\x9f\x98\x80\xef\xbf\xbd" "A\xef\xbf\xbd"sv
        && decoded_le.invalid_sequences == std::vector<Range>{{4, 2}, {8, 1}},
        "UTF-16LE surrogate pair, detached lead and odd trailing byte");
    const Bytes be{0xd8, 0x3d, 0xde, 0};
    const MemorySource utf16_be(be);
    check(inspect_text(utf16_be, utf16_be.extent(), TextEncoding::utf16_be).utf8 == "\xf0\x9f\x98\x80"sv,
        "UTF-16BE surrogate pair");
    expect(ErrorCode::limit_exceeded, [&] {
        (void)inspect_text(utf16_be, utf16_be.extent(), TextEncoding::utf16_be, 3);
    });
}

void validate_gaps(std::span<const std::uint8_t> left, std::span<const std::uint8_t> right,
    const DiffResult& result) {
    check(result.complete, "Random diff unexpectedly reached its hunk limit");
    Offset a = 0;
    Offset b = 0;
    for (const auto& hunk : result.hunks) {
        check(Range{0, left.size()}.contains(hunk.left) && Range{0, right.size()}.contains(hunk.right)
            && hunk.left.offset >= a && hunk.right.offset >= b, "Diff range bounds and ordering");
        check(std::ranges::equal(left.subspan(a, hunk.left.offset - a), right.subspan(b, hunk.right.offset - b)),
            "Unreported gap differs");
        check((hunk.left.length == 0) == (hunk.kind == DiffKind::insertion)
            && (hunk.right.length == 0) == (hunk.kind == DiffKind::deletion), "Diff hunk kind");
        a = hunk.left.offset + hunk.left.length;
        b = hunk.right.offset + hunk.right.length;
    }
    check(std::ranges::equal(left.subspan(a), right.subspan(b)), "Unreported suffix differs");
}

void test_diff() {
    constexpr auto text = "before-The middle region remains unmodified.stale/end"sv;
    constexpr auto modified = "before-++The middle region remains unmodified.fresh/end"sv;
    const auto old = bytes(text);
    const auto updated = bytes(modified);
    const MemorySource left(old);
    const MemorySource right(updated);
    const auto result = diff_bytes(left, left.extent(), right, right.extent());
    check(result.hunks == std::vector<DiffHunk>{
        {DiffKind::insertion, {7, 0}, {7, 2}},
        {DiffKind::replacement, {text.find("stale"), 5}, {modified.find("fresh"), 5}}},
        "Resynchronize after an insertion before a later replacement");
    const auto reverse = diff_bytes(right, right.extent(), left, left.extent());
    check(reverse.hunks[0] == DiffHunk{DiffKind::deletion, {7, 2}, {7, 0}}, "Reverse diff reports a deletion");
    const auto limited = diff_bytes(left, left.extent(), right, right.extent(), {.max_hunks = 1});
    check(!limited.complete && limited.hunks.size() == 1, "Diff hunk limit");

    const auto a = bytes("!abcdx");
    const auto b = bytes("??aBCde");
    const MemorySource aligned_left(a);
    const MemorySource aligned_right(b);
    const auto aligned = diff_bytes(aligned_left, {1, 5}, aligned_right, {2, 5}, {.mode = DiffMode::aligned});
    check(aligned.hunks == std::vector<DiffHunk>{
        {DiffKind::replacement, {2, 2}, {3, 2}}, {DiffKind::replacement, {5, 1}, {6, 1}}},
        "Aligned diff reports exact runs and retains each input's origin");
    check(diff_bytes(left, left.extent(), left, left.extent()).hunks.empty(), "Identical sources match");
    const auto inserted = diff_bytes(left, {3, 0}, right, {5, 2});
    check(inserted.hunks == std::vector<DiffHunk>{{DiffKind::insertion, {3, 0}, {5, 2}}}, "Empty left range");

    Bytes boundary(128 * 1024, 0);
    auto altered = boundary;
    std::fill_n(altered.begin() + 64 * 1024 - 2, 4, 0xff);
    const MemorySource boundary_left(boundary);
    const MemorySource boundary_right(altered);
    const auto crossing = diff_bytes(boundary_left, boundary_left.extent(), boundary_right, boundary_right.extent(),
        {.mode = DiffMode::aligned});
    check(crossing.hunks == std::vector<DiffHunk>{
        {DiffKind::replacement, {64 * 1024 - 2, 4}, {64 * 1024 - 2, 4}}}, "Hunk across comparison blocks");

    std::mt19937 random(431);
    for (unsigned trial = 0; trial < 400; ++trial) {
        Bytes first(random() % 80);
        Bytes second(random() % 80);
        for (auto& byte : first) byte = static_cast<std::uint8_t>(random() % 8);
        for (auto& byte : second) byte = static_cast<std::uint8_t>(random() % 8);
        const MemorySource first_source(first);
        const MemorySource second_source(second);
        for (const auto mode : {DiffMode::aligned, DiffMode::resynchronize}) {
            validate_gaps(first, second, diff_bytes(first_source, first_source.extent(),
                second_source, second_source.extent(), {.mode = mode, .lookahead_bytes = 12, .anchor_bytes = 3}));
        }
    }
}

void test_annotation_map() {
    const Bytes raw(64, 0);
    const MemorySource source(raw);
    const SliceSource disk_partition(source, {10, 40});
    const std::array parts{Range{20, 6}, Range{3, 5}};
    const FragmentSource file(disk_partition, parts);
    const SliceSource window(file, {4, 5});
    const std::vector<FragmentExtent> expected{{{1, 1}, {35, 1}}, {{2, 2}, {13, 2}}};
    check(map_source_ranges(window, {1, 3}) == expected, "Nested slice and non-contiguous source mapping");
    const HexAnnotation annotation{{0, 5}, AnnotationKind::record, "record",
        {{{1, 3}, AnnotationKind::field, "field", {}, {}}}, {}};
    const auto projected = project_annotations(window, annotation);
    check(projected.children[0].source_extents == expected && annotation.children[0].source_extents.empty(),
        "Project a custom annotation tree without mutating the original");
    expect(ErrorCode::invalid_argument, [&] {
        (void)project_annotations(window, {{0, 2}, AnnotationKind::record, "record",
            {{{2, 1}, AnnotationKind::field, "outside", {}, {}}}, {}});
    });
}

} // namespace

int main() {
    try {
        test_search();
        test_number_inspector();
        test_text_inspector();
        test_diff();
        test_annotation_map();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
