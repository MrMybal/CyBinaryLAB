#include <cybinarylab/steganalysis.hpp>

#include "detail.hpp"

#include <cmath>

namespace cybinarylab {
namespace {

using namespace detail;
using namespace std::string_view_literals;

std::vector<std::string> png_channels(std::uint8_t color_type) {
    switch (color_type) {
    case 0: return {"Y"};
    case 2: return {"R", "G", "B"};
    case 4: return {"Y", "A"};
    case 6: return {"R", "G", "B", "A"};
    default: throw Error(ErrorCode::unsupported, "Indexed PNG samples are unsupported");
    }
}

int paeth(int left, int above, int diagonal) {
    const int predicted = left + above - diagonal;
    const int left_distance = std::abs(predicted - left);
    const int above_distance = std::abs(predicted - above);
    const int diagonal_distance = std::abs(predicted - diagonal);
    if (left_distance <= above_distance && left_distance <= diagonal_distance) return left;
    return above_distance <= diagonal_distance ? above : diagonal;
}

Samples png_samples(const ByteSource& source, const PngInfo& png, SampleLimits limits, std::stop_token stop) {
    require(png.bit_depth == 8 && !png.interlaced, ErrorCode::unsupported,
        "Bit-plane analysis requires non-interlaced 8-bit PNG");
    Samples samples{SampleDomain::image, png.width, png.height, 8, 0, png_channels(png.color_type), {}};
    const auto channels = samples.channels.size();
    const auto row_samples = sized(multiply(png.width, channels), limits.max_samples);
    const auto sample_count = sized(multiply(row_samples, png.height), limits.max_samples);
    const auto filtered_size = sized(multiply(Offset{row_samples} + 1, png.height),
        std::numeric_limits<std::size_t>::max());
    Bytes compressed;
    for (const auto& chunk : png.chunks) {
        if (chunk.type != "IDAT") continue;
        check_stop(stop);
        const auto length = sized(chunk.data.length, limits.max_encoded_bytes - compressed.size());
        require(length <= compressed.max_size() - compressed.size(), ErrorCode::limit_exceeded,
            "PNG compressed data is too large");
        const auto start = compressed.size();
        compressed.resize(start + length);
        if (length != 0) source.read(chunk.data.offset, std::span(compressed).subspan(start));
    }
    const auto filtered = inflate(compressed, filtered_size, true);
    samples.values.resize(sample_count);
    for (std::size_t y = 0; y < png.height; ++y) {
        check_stop(stop);
        const auto row = y * row_samples;
        const auto encoded = y * (row_samples + 1);
        const auto filter = filtered[encoded];
        require(filter <= 4, ErrorCode::invalid_format, "Invalid PNG scanline filter");
        for (std::size_t x = 0; x < row_samples; ++x) {
            const int left = x >= channels ? samples.values[row + x - channels] : 0;
            const int above = y != 0 ? samples.values[row + x - row_samples] : 0;
            const int diagonal = y != 0 && x >= channels ? samples.values[row + x - row_samples - channels] : 0;
            int predictor = 0;
            switch (filter) {
            case 1: predictor = left; break;
            case 2: predictor = above; break;
            case 3: predictor = (left + above) / 2; break;
            case 4: predictor = paeth(left, above, diagonal); break;
            }
            samples.values[row + x] = static_cast<std::uint8_t>(filtered[encoded + x + 1] + predictor);
        }
    }
    return samples;
}

Samples bmp_samples(const ByteSource& source, const BmpInfo& bmp, SampleLimits limits, std::stop_token stop) {
    const std::size_t channels = bmp.bits_per_pixel / 8;
    const auto width = sized(multiply(bmp.width, channels), limits.max_samples);
    const auto count = sized(multiply(width, bmp.height), limits.max_samples);
    sized(bmp.pixels.length, limits.max_encoded_bytes);
    Samples samples{SampleDomain::image, bmp.width, bmp.height, 8, 0, {"R", "G", "B"}, {}};
    if (channels == 4) samples.channels.push_back("X");
    samples.values.resize(count);
    Bytes row(width);
    for (std::size_t y = 0; y < bmp.height; ++y) {
        check_stop(stop);
        const auto file_row = bmp.top_down ? y : bmp.height - 1 - y;
        source.read(bmp.pixels.offset + file_row * bmp.row_stride, row);
        for (std::size_t x = 0; x < width; x += channels) {
            const auto index = y * width + x;
            samples.values[index] = row[x + 2];
            samples.values[index + 1] = row[x + 1];
            samples.values[index + 2] = row[x];
            if (channels == 4) samples.values[index + 3] = row[x + 3];
        }
    }
    return samples;
}

Samples wave_samples(const ByteSource& source, const WaveInfo& wave, SampleLimits limits, std::stop_token stop) {
    require(wave.codec == 1 && (wave.bits_per_sample == 8 || wave.bits_per_sample == 16),
        ErrorCode::unsupported, "Bit-plane analysis requires integer 8-bit or 16-bit PCM");
    const auto bytes_per_sample = wave.bits_per_sample / 8;
    const auto count = sized(wave.samples.length / bytes_per_sample, limits.max_samples);
    sized(wave.samples.length, limits.max_encoded_bytes);
    Samples samples{SampleDomain::audio, wave.samples.length / wave.block_alignment, 1,
        static_cast<std::uint8_t>(wave.bits_per_sample), wave.sample_rate, {}, {}};
    for (unsigned i = 0; i < wave.channels; ++i) samples.channels.push_back(std::to_string(i));
    samples.values.reserve(count);
    visit_blocks(source, wave.samples, stop, [&](auto bytes) {
        for (std::size_t i = 0; i < bytes.size(); i += bytes_per_sample) {
            samples.values.push_back(bytes_per_sample == 1 ? bytes[i] : le16(bytes.data() + i));
        }
    });
    return samples;
}

Offset validate_samples(const Samples& samples, std::uint8_t bit) {
    require(samples.rows > 0 && !samples.channels.empty() && samples.bits_per_sample > 0
        && samples.bits_per_sample <= 16 && bit < samples.bits_per_sample,
        ErrorCode::invalid_argument, "Invalid sample layout or bit index");
    const auto positions = multiply(samples.columns, samples.rows);
    require(multiply(positions, samples.channels.size()) == samples.values.size(),
        ErrorCode::invalid_argument, "Sample count does not match the layout");
    return positions;
}

void validate_channel(const Samples& samples, std::uint32_t channel) {
    require(channel < samples.channels.size(), ErrorCode::invalid_argument, "Sample channel does not exist");
}

double bit_entropy(Offset zeros, Offset ones) {
    if (zeros == 0 || ones == 0) return 0;
    const auto p = static_cast<double>(ones) / static_cast<double>(zeros + ones);
    return -p * std::log2(p) - (1 - p) * std::log2(1 - p);
}

int roughness(const std::array<int, 4>& pixels) {
    return std::abs(pixels[1] - pixels[0]) + std::abs(pixels[2] - pixels[1])
        + std::abs(pixels[3] - pixels[2]);
}

} // namespace

Samples decode_samples(const ByteSource& source, Range available, SampleLimits limits, std::stop_token stop) {
    check_range(source, available);
    check_stop(stop);
    if (available.length >= 8 &&
        is(record<8>(source, available, available.offset).data(), "\x89PNG\r\n\x1a\n"sv)) {
        return png_samples(source, inspect_png(source, available, limits.parse, stop), limits, stop);
    }
    if (available.length >= 2 && is(record<2>(source, available, available.offset).data(), "BM")) {
        return bmp_samples(source, inspect_bmp(source, available), limits, stop);
    }
    if (available.length >= 12) {
        const auto header = record<12>(source, available, available.offset);
        if (is(header.data(), "RIFF") && is(header.data() + 8, "WAVE")) {
            return wave_samples(source, inspect_wave(source, available, limits.parse, stop), limits, stop);
        }
    }
    throw Error(ErrorCode::unsupported, "No sample decoder for the supplied format");
}

Bytes bit_plane(const Samples& samples, std::uint32_t channel, std::uint8_t bit, std::stop_token stop) {
    check_stop(stop);
    const auto count = validate_samples(samples, bit);
    validate_channel(samples, channel);
    Bytes plane;
    plane.reserve(static_cast<std::size_t>(count));
    for (std::size_t i = channel; i < samples.values.size(); i += samples.channels.size()) {
        if ((plane.size() & 0x3fffu) == 0) check_stop(stop);
        plane.push_back(static_cast<std::uint8_t>((samples.values[i] >> bit) & 1));
    }
    return plane;
}

BitStatistics bit_statistics(const Samples& samples, std::uint32_t channel, std::uint8_t bit,
    std::stop_token stop) {
    check_stop(stop);
    const auto count = validate_samples(samples, bit);
    validate_channel(samples, channel);
    std::vector<Offset> counts(std::size_t{1} << samples.bits_per_sample);
    BitStatistics result{};
    unsigned previous = 0;
    for (std::size_t i = 0; i < count; ++i) {
        if ((i & 0x3fffu) == 0) check_stop(stop);
        const auto sample = samples.values[i * samples.channels.size() + channel];
        require(sample < counts.size(), ErrorCode::invalid_argument, "Sample exceeds declared bit depth");
        ++counts[sample];
        const unsigned set = (sample >> bit) & 1u;
        result.ones += set;
        result.transitions += i != 0 && set != previous;
        previous = set;
    }
    result.zeros = count - result.ones;
    result.entropy = bit_entropy(result.zeros, result.ones);
    const auto mask = std::size_t{1} << bit;
    for (std::size_t i = 0; i < counts.size(); ++i) {
        if ((i & mask) != 0) continue;
        const auto total = counts[i] + counts[i | mask];
        if (total < 10) continue;
        const auto difference = static_cast<double>(counts[i]) - static_cast<double>(counts[i | mask]);
        result.pair_chi_square += difference * difference / static_cast<double>(total);
        ++result.chi_square_pairs;
    }
    return result;
}

RsStatistics rs_statistics(const Samples& samples, std::uint32_t channel, std::stop_token stop) {
    check_stop(stop);
    validate_samples(samples, 0);
    validate_channel(samples, channel);
    require(samples.domain == SampleDomain::image && samples.bits_per_sample == 8,
        ErrorCode::unsupported, "RS statistics require 8-bit image samples");
    RsStatistics result{};
    if (samples.columns < 4) return result;
    for (Offset y = 0; y < samples.rows; ++y) {
        check_stop(stop);
        for (Offset x = 0; x <= samples.columns - 4; x += 4) {
            if ((x & 0x3fffu) == 0) check_stop(stop);
            const auto start = ((y * samples.columns + x) * samples.channels.size()) + channel;
            std::array<int, 4> group{};
            for (std::size_t i = 0; i < group.size(); ++i) {
                group[i] = samples.values[static_cast<std::size_t>(start + i * samples.channels.size())];
                require(group[i] <= 255, ErrorCode::invalid_argument, "Sample exceeds declared bit depth");
            }
            const auto original = roughness(group);
            auto flipped = group;
            flipped[0] ^= 1;
            flipped[2] ^= 1;
            const auto positive = roughness(flipped);
            flipped[0] = ((group[0] + 1) ^ 1) - 1;
            flipped[2] = ((group[2] + 1) ^ 1) - 1;
            const auto negative = roughness(flipped);
            ++result.groups;
            result.regular += positive > original;
            result.singular += positive < original;
            result.inverse_regular += negative > original;
            result.inverse_singular += negative < original;
        }
    }
    return result;
}

Bytes extract_bits(const Samples& samples, const BitProfile& profile, std::stop_token stop) {
    check_stop(stop);
    const auto positions = validate_samples(samples, profile.bit);
    require(!profile.channels.empty() && profile.skip_positions <= positions,
        ErrorCode::invalid_argument, "Invalid bit extraction profile");
    for (auto channel : profile.channels) validate_channel(samples, channel);
    const auto size = std::min<Offset>(
        multiply(positions - profile.skip_positions, profile.channels.size()) / 8, profile.max_bytes);
    Bytes result(static_cast<std::size_t>(size));
    std::size_t written = 0;
    unsigned bit_index = 0;
    for (Offset p = profile.skip_positions; p < positions && written < result.size(); ++p) {
        if ((p & 0x3fffu) == 0) check_stop(stop);
        const auto position = profile.traversal == Traversal::rows ? p
            : (p % samples.rows) * samples.columns + p / samples.rows;
        for (const auto channel : profile.channels) {
            const auto index = static_cast<std::size_t>(position * samples.channels.size() + channel);
            const auto shift = profile.order == BitOrder::most_significant_first ? 7 - bit_index : bit_index;
            result[written] |= static_cast<std::uint8_t>(((samples.values[index] >> profile.bit) & 1u) << shift);
            if (++bit_index == 8) {
                bit_index = 0;
                if (++written == result.size()) break;
            }
        }
    }
    return result;
}

} // namespace cybinarylab
