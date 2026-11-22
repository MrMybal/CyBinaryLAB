#pragma once

#include <cybinarylab/formats.hpp>

namespace cybinarylab {

enum class SampleDomain { image, audio };

struct Samples {
    SampleDomain domain{};
    Offset columns{}; // Image width or audio frame count.
    std::uint32_t rows{}; // One for audio.
    std::uint8_t bits_per_sample{};
    std::uint32_t sample_rate{}; // Zero for images.
    std::vector<std::string> channels;
    std::vector<std::uint16_t> values; // Row-major, with channels interleaved.
};

struct SampleLimits {
    Offset max_samples{32ull * 1024 * 1024};
    Offset max_encoded_bytes{128ull * 1024 * 1024};
    ParseLimits parse;
};

[[nodiscard]] CYBINARYLAB_EXPORT Samples decode_samples(
    const ByteSource& source, Range available, SampleLimits limits = {}, std::stop_token stop = {});
[[nodiscard]] CYBINARYLAB_EXPORT Bytes bit_plane(
    const Samples& samples, std::uint32_t channel, std::uint8_t bit, std::stop_token stop = {});

struct BitStatistics {
    Offset zeros{};
    Offset ones{};
    Offset transitions{};
    double entropy{};
    double pair_chi_square{}; // Pairs of sample values differing in the selected bit.
    std::size_t chi_square_pairs{}; // Number of pairs with expected counts of at least 5.
};

[[nodiscard]] CYBINARYLAB_EXPORT BitStatistics bit_statistics(
    const Samples& samples, std::uint32_t channel, std::uint8_t bit, std::stop_token stop = {});

struct RsStatistics {
    Offset groups{};
    Offset regular{};
    Offset singular{};
    Offset inverse_regular{};
    Offset inverse_singular{};
};

[[nodiscard]] CYBINARYLAB_EXPORT RsStatistics rs_statistics(
    const Samples& samples, std::uint32_t channel, std::stop_token stop = {});

enum class Traversal { rows, columns };
enum class BitOrder { most_significant_first, least_significant_first };

struct BitProfile {
    std::vector<std::uint32_t> channels{0}; // In the order to read per pixel or frame.
    std::uint8_t bit{};
    Traversal traversal{Traversal::rows};
    BitOrder order{BitOrder::most_significant_first};
    Offset skip_positions{};
    std::size_t max_bytes{1024 * 1024};
};

[[nodiscard]] CYBINARYLAB_EXPORT Bytes extract_bits(
    const Samples& samples, const BitProfile& profile, std::stop_token stop = {});

} // namespace cybinarylab
