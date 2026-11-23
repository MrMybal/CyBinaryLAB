#pragma once

#include <cybinarylab/formats.hpp>

namespace cybinarylab {

struct SignatureRule {
    std::string format;
    Bytes pattern;
    Offset relative_offset{};
    std::vector<std::string> extensions;
    bool search_embedded{};
};

enum class Verification { signature, structure, incomplete, unsupported, invalid, limit_reached };

struct Detection {
    std::string format;
    Offset offset{};
    Range signature;
    Verification verification{};
    std::optional<Range> bytes; // Exact extent when independently validated.
    std::vector<std::string> extensions;
    std::string detail;
};

struct ScanOptions {
    ParseLimits parse;
    std::size_t max_candidates{100'000};
    std::size_t max_hits{4'096};
    bool include_unverified{};
    // Bytes all candidate validations of one scan may read together. Once spent, the remaining
    // candidates are reported with Verification::limit_reached and the result is incomplete.
    Offset max_total_validation_bytes{2ull << 30};
};

struct ScanResult {
    std::vector<Detection> hits;
    bool complete{true}; // False when a scan count or validation budget interrupts the search.
};

class CYBINARYLAB_EXPORT SignatureScanner {
public:
    explicit SignatureScanner(std::vector<SignatureRule> additional_rules = {});

    [[nodiscard]] std::vector<Detection> identify(
        const ByteSource& source, Range available, ParseLimits limits = {},
        std::stop_token stop = {}) const;
    [[nodiscard]] ScanResult scan(
        const ByteSource& source, Range available, ScanOptions options = {},
        std::stop_token stop = {}) const;

private:
    std::vector<SignatureRule> rules_;
};

[[nodiscard]] CYBINARYLAB_EXPORT bool extension_matches(
    const Detection& detection, std::string_view extension);

struct EntropyOptions {
    std::size_t window_bytes{4096};
    std::size_t step_bytes{4096};
    std::size_t max_points{250'000};
};

struct EntropyPoint {
    Range bytes;
    double bits_per_byte{};
};

[[nodiscard]] CYBINARYLAB_EXPORT std::vector<EntropyPoint> entropy(
    const ByteSource& source, Range range, EntropyOptions options = {}, std::stop_token stop = {});

struct StringOptions {
    std::size_t min_length{4};
    std::size_t max_preview_bytes{1024};
    std::size_t max_hits{4096};
};

struct StringHit {
    Range bytes;
    std::string preview;
};

struct StringResult {
    std::vector<StringHit> hits;
    bool complete{true};
};

[[nodiscard]] CYBINARYLAB_EXPORT StringResult find_ascii_strings(
    const ByteSource& source, Range range, StringOptions options = {}, std::stop_token stop = {});

} // namespace cybinarylab
