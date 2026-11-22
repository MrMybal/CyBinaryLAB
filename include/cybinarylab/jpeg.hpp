#pragma once

#include <cybinarylab/source.hpp>

#include <array>

namespace cybinarylab {

struct JpegLimits {
    Offset max_encoded_bytes{128ull * 1024 * 1024};
    Offset max_coefficients{16ull * 1024 * 1024};
};

struct JpegComponent {
    int id{};
    std::uint32_t block_columns{};
    std::uint32_t block_rows{};
    std::array<std::uint16_t, 64> quantization{};
    // Row-major blocks, with 64 coefficients in natural (non-zigzag) order.
    std::vector<std::array<std::int16_t, 64>> blocks;
};

struct JpegCoefficients {
    std::uint32_t width{};
    std::uint32_t height{};
    bool progressive{};
    std::vector<JpegComponent> components;
};

struct JpegCoefficientStatistics {
    Offset zeros{};
    Offset even_nonzero{};
    Offset odd_nonzero{};
    Offset negative{};
};

[[nodiscard]] CYBINARYLAB_EXPORT bool jpeg_available() noexcept;
[[nodiscard]] CYBINARYLAB_EXPORT JpegCoefficients read_jpeg_coefficients(
    const ByteSource& source, Range available, JpegLimits limits = {}, std::stop_token stop = {});
[[nodiscard]] CYBINARYLAB_EXPORT std::array<JpegCoefficientStatistics, 64> jpeg_coefficient_statistics(
    const JpegComponent& component, std::stop_token stop = {});

} // namespace cybinarylab
