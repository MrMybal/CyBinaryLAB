// Hex pattern parsing and masked search: parse_hex_pattern, find_hex.
//
// Input layout: a textual pattern up to the first '\n' (at most 512 bytes), then the haystack.
// A second pass builds a binary pattern from the leading bytes, so that wildcard layouts are
// reached even when the text is not a valid pattern. Hits are compared with a naive search.

#include "fuzz_common.hpp"

#include <cybinarylab/hex.hpp>

#include <algorithm>
#include <string_view>

namespace {

using namespace cybinarylab;

bool matches_at(std::span<const std::uint8_t> haystack, std::size_t position, std::span<const HexByte> pattern) {
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        if (((haystack[position + i] ^ pattern[i].value) & pattern[i].mask) != 0) return false;
    }
    return true;
}

void search(std::span<const std::uint8_t> haystack, std::span<const HexByte> pattern) {
    const MemorySource source(haystack);
    HexSearchOptions options;
    options.max_hits = 256;
    // Offset 1 exercises non-zero range starts.
    for (const Offset start : {Offset{0}, Offset{1}}) {
        if (start > haystack.size()) continue;
        const Range range{start, haystack.size() - start};
        fuzz::guard([&] {
            const auto result = find_hex(source, range, pattern, options);
            std::size_t expected = 0;
            if (pattern.size() <= range.length) {
                for (std::size_t p = static_cast<std::size_t>(start); p + pattern.size() <= haystack.size(); ++p) {
                    expected += matches_at(haystack, p, pattern);
                }
            }
            for (std::size_t i = 0; i < result.hits.size(); ++i) {
                const auto hit = result.hits[i];
                fuzz::expect(range.contains(hit) && hit.length == pattern.size(), "find_hex hit outside range");
                fuzz::expect(matches_at(haystack, static_cast<std::size_t>(hit.offset), pattern),
                    "find_hex reported a non-matching position");
                fuzz::expect(i == 0 || result.hits[i - 1].offset < hit.offset, "find_hex hits out of order");
            }
            if (result.complete) {
                fuzz::expect(result.hits.size() == expected, "find_hex missed a match");
            } else {
                fuzz::expect(result.hits.size() == options.max_hits && expected > options.max_hits,
                    "find_hex incomplete without reaching max_hits");
            }
        });
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const auto bytes = fuzz::input(data, size);
    const auto limit = std::min<std::size_t>(size, 512);
    const auto newline = std::find(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(limit), '\n');
    const auto text_size = static_cast<std::size_t>(newline - bytes.begin());
    const std::string_view text(reinterpret_cast<const char*>(bytes.data()), text_size);
    const auto haystack = bytes.subspan(std::min(size, text_size + 1));

    fuzz::guard([&] {
        const auto pattern = parse_hex_pattern(text);
        fuzz::expect(!pattern.empty(), "parse_hex_pattern returned an empty pattern");
        search(haystack, pattern);
    });

    if (size >= 3) {
        const std::size_t count = std::min<std::size_t>(1 + data[0] % 16, (size - 1) / 2);
        HexPattern pattern;
        for (std::size_t i = 0; i < count; ++i) pattern.push_back({data[1 + 2 * i], data[2 + 2 * i]});
        search(bytes.subspan(1 + 2 * count), pattern);
    }
    return 0;
}
