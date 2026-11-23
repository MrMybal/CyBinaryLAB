#include <cybinarylab/jpeg.hpp>

#include "detail.hpp"

#ifdef CYBINARYLAB_HAS_JPEG
#include "jpeg_backend.h"
#endif

namespace cybinarylab {

bool jpeg_available() noexcept {
#ifdef CYBINARYLAB_HAS_JPEG
    return true;
#else
    return false;
#endif
}

#ifdef CYBINARYLAB_HAS_JPEG
JpegCoefficients read_jpeg_coefficients(
    const ByteSource& source, Range available, JpegLimits limits, std::stop_token stop) {
    detail::check_stop(stop);
    const auto encoded = read_bytes(source, available,
        std::min<Offset>(limits.max_encoded_bytes, std::numeric_limits<unsigned long>::max()));
    detail::require(!encoded.empty(), ErrorCode::truncated, "Empty JPEG input");
    struct Decoded {
        cy_jpeg_image data{};
        ~Decoded() { cy_jpeg_free(&data); }
    } decoded;
    const auto status = cy_jpeg_read(encoded.data(), static_cast<unsigned long>(encoded.size()),
        limits.max_coefficients, [](void* context) -> int {
            return static_cast<std::stop_token*>(context)->stop_requested();
        }, &stop, &decoded.data);
    switch (status) {
    case CY_JPEG_OK: break;
    case CY_JPEG_LIMIT: throw Error(ErrorCode::limit_exceeded, "JPEG coefficient or scan limit exceeded");
    case CY_JPEG_IO: throw Error(ErrorCode::io, "Could not allocate JPEG coefficient buffer");
    case CY_JPEG_UNSUPPORTED: throw Error(ErrorCode::unsupported, "Unsupported JPEG coefficient layout");
    case CY_JPEG_CANCELLED: throw Error(ErrorCode::cancelled, "Operation cancelled");
    default: throw Error(ErrorCode::invalid_format, "JPEG coefficient decoding failed");
    }

    JpegCoefficients image{decoded.data.width, decoded.data.height, decoded.data.progressive != 0, {}};
    auto* values = decoded.data.coefficients;
    for (unsigned i = 0; i < decoded.data.components; ++i) {
        const auto& component = decoded.data.component[i];
        JpegComponent coefficients{component.id, component.columns, component.rows, {}, {}};
        std::ranges::copy(component.quantization, coefficients.quantization.begin());
        coefficients.blocks.resize(static_cast<std::size_t>(component.columns) * component.rows);
        for (std::size_t block = 0; block < coefficients.blocks.size(); ++block) {
            if ((block & 0x3fffu) == 0) detail::check_stop(stop);
            auto& destination = coefficients.blocks[block];
            std::copy_n(values, destination.size(), destination.begin());
            values += destination.size();
        }
        image.components.push_back(std::move(coefficients));
    }
    return image;
}
#else
JpegCoefficients read_jpeg_coefficients(const ByteSource&, Range, JpegLimits, std::stop_token) {
    throw Error(ErrorCode::unsupported, "JPEG coefficients require CYBINARYLAB_WITH_JPEG");
}
#endif

std::array<JpegCoefficientStatistics, 64> jpeg_coefficient_statistics(
    const JpegComponent& component, std::stop_token stop) {
    detail::check_stop(stop);
    detail::require(Offset{component.block_columns} * component.block_rows == component.blocks.size(),
        ErrorCode::invalid_argument, "JPEG coefficient count does not match its layout");
    std::array<JpegCoefficientStatistics, 64> result{};
    for (std::size_t i = 0; i < component.blocks.size(); ++i) {
        if ((i & 0x3fffu) == 0) detail::check_stop(stop);
        const auto& block = component.blocks[i];
        for (std::size_t coefficient = 0; coefficient < block.size(); ++coefficient) {
            auto& counts = result[coefficient];
            const auto value = block[coefficient];
            if (value == 0) {
                ++counts.zeros;
            } else {
                ++(value % 2 == 0 ? counts.even_nonzero : counts.odd_nonzero);
                counts.negative += value < 0;
            }
        }
    }
    return result;
}

} // namespace cybinarylab
