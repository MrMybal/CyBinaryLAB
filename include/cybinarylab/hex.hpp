#pragma once

#include <cybinarylab/fragments.hpp>
#include <cybinarylab/scan.hpp>

namespace cybinarylab {

struct HexByte {
    std::uint8_t value{};
    std::uint8_t mask{0xff};
};

using HexPattern = std::vector<HexByte>;

// Accepts hex pairs and nibble wildcards, with optional ASCII whitespace between pairs.
[[nodiscard]] CYBINARYLAB_EXPORT HexPattern parse_hex_pattern(std::string_view text);

struct HexSearchOptions {
    std::size_t max_hits{4096};
};

struct HexSearchResult {
    std::vector<Range> hits; // Includes overlapping matches, in source order.
    bool complete{true};   // False when another hit would exceed max_hits.
};

[[nodiscard]] CYBINARYLAB_EXPORT HexSearchResult find_hex(
    const ByteSource& source, Range range, std::span<const HexByte> pattern,
    HexSearchOptions options = {}, std::stop_token stop = {});

struct IntegerValue {
    std::uint64_t unsigned_value{};
    std::int64_t signed_value{}; // Two's-complement interpretation at the selected width.
};

struct FloatingValue {
    double value{};
    std::uint64_t bits{}; // Original IEEE 754 bits, including the NaN payload.
};

// Integer widths are 1 through 8 bytes. Float widths are 4 and 8 bytes.
[[nodiscard]] CYBINARYLAB_EXPORT IntegerValue inspect_integer(
    const ByteSource& source, Range range, ByteOrder order);
[[nodiscard]] CYBINARYLAB_EXPORT FloatingValue inspect_float(
    const ByteSource& source, Range range, ByteOrder order);

enum class TextEncoding { ascii, utf8, utf16_le, utf16_be };

struct TextValue {
    std::string utf8;
    std::vector<Range> invalid_sequences; // Each replaced subsequence in source coordinates.
};

[[nodiscard]] CYBINARYLAB_EXPORT TextValue inspect_text(
    const ByteSource& source, Range range, TextEncoding encoding, Offset max_bytes = 64 * 1024,
    std::stop_token stop = {});

enum class DiffMode { aligned, resynchronize };
enum class DiffKind { replacement, insertion, deletion };

struct DiffHunk {
    DiffKind kind{};
    Range left;
    Range right;
    bool operator==(const DiffHunk&) const = default;
};

struct DiffOptions {
    DiffMode mode{DiffMode::resynchronize};
    std::size_t max_hunks{4096};
    std::size_t lookahead_bytes{32 * 1024}; // Maximum displacement tried per side.
    std::size_t anchor_bytes{8};          // Minimum run used to realign the interior.
};

struct DiffResult {
    std::vector<DiffHunk> hunks;
    bool complete{true}; // False when another hunk would exceed max_hunks.
};

// Hunks are ordered on both sides. Gaps between them are equal byte sequences.
// For insertions or deletions, the empty range still identifies the position on that side.
[[nodiscard]] CYBINARYLAB_EXPORT DiffResult diff_bytes(
    const ByteSource& left, Range left_range, const ByteSource& right, Range right_range,
    DiffOptions options = {}, std::stop_token stop = {});

enum class AnnotationKind { artifact, signature, record, field, data, note };

struct HexAnnotation {
    Range bytes;
    AnnotationKind kind{};
    std::string label;
    std::vector<HexAnnotation> children;
    std::vector<FragmentExtent> source_extents; // Coordinates in the root source understood by the library.
};

// Projects through any combination of the built-in SliceSource and FragmentSource views.
// A caller-provided ByteSource is treated as the root of its own coordinate system.
[[nodiscard]] CYBINARYLAB_EXPORT std::vector<FragmentExtent> map_source_ranges(
    const ByteSource& source, Range range, std::stop_token stop = {});
[[nodiscard]] CYBINARYLAB_EXPORT HexAnnotation project_annotations(
    const ByteSource& source, HexAnnotation annotation, std::stop_token stop = {});

// Builds an annotation tree from a signature result. Validated PNG, BMP, WAV and ZIP
// artifacts get detailed records, with all nodes mapped back to the root source.
[[nodiscard]] CYBINARYLAB_EXPORT HexAnnotation annotate_detection(
    const ByteSource& source, const Detection& detection, ParseLimits limits = {},
    std::stop_token stop = {});

} // namespace cybinarylab
