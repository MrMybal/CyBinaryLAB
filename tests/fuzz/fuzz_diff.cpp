// Binary diff: diff_bytes in aligned and resynchronizing modes.
//
// Input layout: byte 0 selects the split point, byte 1 the lookahead, byte 2 the anchor size
// and the hunk limit; the rest is split into the left and right inputs. The documented
// contract is checked: ordered hunks whose gaps are equal byte sequences.

#include "fuzz_common.hpp"

#include <cybinarylab/hex.hpp>

#include <algorithm>

namespace {

using namespace cybinarylab;

bool equal(std::span<const std::uint8_t> left, Offset a, std::span<const std::uint8_t> right, Offset b, Offset length) {
    return std::equal(left.begin() + static_cast<std::ptrdiff_t>(a),
        left.begin() + static_cast<std::ptrdiff_t>(a + length), right.begin() + static_cast<std::ptrdiff_t>(b));
}

void check(std::span<const std::uint8_t> left, std::span<const std::uint8_t> right, const DiffResult& result) {
    Offset l = 0;
    Offset r = 0;
    for (const auto& hunk : result.hunks) {
        fuzz::expect(hunk.left.offset >= l && hunk.right.offset >= r, "diff hunks out of order");
        fuzz::expect(hunk.left.offset + hunk.left.length <= left.size()
            && hunk.right.offset + hunk.right.length <= right.size(), "diff hunk outside its input");
        fuzz::expect(hunk.left.length != 0 || hunk.right.length != 0, "empty diff hunk");
        const auto gap = hunk.left.offset - l;
        fuzz::expect(gap == hunk.right.offset - r && equal(left, l, right, r, gap),
            "diff gap between hunks is not an equal byte sequence");
        const auto expected_kind = hunk.left.length == 0 ? DiffKind::insertion
            : hunk.right.length == 0 ? DiffKind::deletion : DiffKind::replacement;
        fuzz::expect(hunk.kind == expected_kind, "diff hunk kind does not match its ranges");
        l = hunk.left.offset + hunk.left.length;
        r = hunk.right.offset + hunk.right.length;
    }
    if (result.complete) {
        fuzz::expect(left.size() - l == right.size() - r && equal(left, l, right, r, left.size() - l),
            "diff tail is not an equal byte sequence");
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size < 3) return 0;
    const auto body = fuzz::input(data, size).subspan(3);
    const auto split = body.size() * data[0] / 255;
    const auto left = body.first(split);
    const auto right = body.subspan(split);
    const MemorySource left_source(left);
    const MemorySource right_source(right);

    DiffOptions options;
    options.lookahead_bytes = 1 + (std::size_t{data[1]} << 2);
    options.anchor_bytes = 1 + data[2] % 16;
    options.max_hunks = 1 + (data[2] >> 4) * 16;
    for (const auto mode : {DiffMode::aligned, DiffMode::resynchronize}) {
        options.mode = mode;
        fuzz::guard([&] {
            check(left, right, diff_bytes(left_source, left_source.extent(), right_source, right_source.extent(), options));
        });
    }
    // Sub-ranges with non-zero offsets on both sides.
    if (left.size() > 2 && right.size() > 2) {
        options.mode = DiffMode::resynchronize;
        fuzz::guard([&] {
            const auto result = diff_bytes(left_source, {1, left.size() - 2}, right_source, {2, right.size() - 2}, options);
            for (const auto& hunk : result.hunks) {
                fuzz::expect(Range{1, left.size() - 2}.contains(hunk.left)
                    && Range{2, right.size() - 2}.contains(hunk.right), "diff hunk outside requested range");
            }
        });
    }
    return 0;
}
