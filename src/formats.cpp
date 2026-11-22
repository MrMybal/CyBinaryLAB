#include <cybinarylab/formats.hpp>

#include "detail.hpp"

#include <bit>
#include <ranges>

namespace cybinarylab {
namespace {

using namespace detail;
using namespace std::string_view_literals;

constexpr auto png_magic = "\x89PNG\r\n\x1a\n"sv;
bool png_depth_valid(std::uint8_t color, std::uint8_t depth) {
    switch (color) {
    case 0: return depth == 1 || depth == 2 || depth == 4 || depth == 8 || depth == 16;
    case 3: return depth == 1 || depth == 2 || depth == 4 || depth == 8;
    case 2:
    case 4:
    case 6: return depth == 8 || depth == 16;
    default: return false;
    }
}

void check_record_limit(std::size_t size, ParseLimits limits) {
    require(size < limits.max_records, ErrorCode::limit_exceeded, "Record count limit exceeded");
}

void check_validation_offset(Offset offset, Offset begin, ParseLimits limits) {
    require(offset - begin <= limits.max_validation_bytes,
        ErrorCode::limit_exceeded, "Structural validation byte limit exceeded");
}

} // namespace

PngInfo inspect_png(const ByteSource& source, Range available, ParseLimits limits, std::stop_token stop) {
    check_range(source, available);
    check_stop(stop);
    const auto header = record<8>(source, available, available.offset);
    require(is(header.data(), png_magic), ErrorCode::invalid_format, "PNG signature missing");
    PngInfo result{};
    bool palette = false;
    bool image_data = false;
    bool image_data_ended = false;
    for (Offset position = available.offset + header.size();;) {
        check_stop(stop);
        check_record_limit(result.chunks.size(), limits);
        const auto fields = record<8>(source, available, position);
        const auto length = be32(fields.data());
        require(length <= 0x7fffffffu, ErrorCode::invalid_format, "PNG chunk length exceeds format limit");
        const auto type = string_bytes(fields.data() + 4, 4);
        require(std::ranges::all_of(type, [](char c) {
            return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
        }), ErrorCode::invalid_format, "Invalid PNG chunk name");
        const Chunk chunk{type, {position, 12ull + length}, {position + 8, length}};
        check_record(available, chunk.record);
        position += chunk.record.length;
        check_validation_offset(position, available.offset, limits);

        if (result.chunks.empty()) {
            require(type == "IHDR" && length == 13, ErrorCode::invalid_format, "Invalid PNG header chunk");
            const auto ihdr = record<13>(source, available, chunk.data.offset);
            result.width = be32(ihdr.data());
            result.height = be32(ihdr.data() + 4);
            result.bit_depth = ihdr[8];
            result.color_type = ihdr[9];
            result.interlaced = ihdr[12] == 1;
            require(result.width > 0 && result.height > 0 && result.width <= 0x7fffffffu
                && result.height <= 0x7fffffffu && png_depth_valid(result.color_type, result.bit_depth)
                && ihdr[10] == 0 && ihdr[11] == 0 && ihdr[12] <= 1,
                ErrorCode::invalid_format, "Invalid PNG image parameters");
        } else if (type == "IDAT") {
            require(!image_data_ended && (result.color_type != 3 || palette),
                ErrorCode::invalid_format, "Invalid PNG image data order");
            image_data = true;
        } else {
            image_data_ended = image_data;
            if (type == "PLTE") {
                require(!palette && !image_data && result.color_type != 0 && result.color_type != 4
                    && length > 0 && length <= 768 && length % 3 == 0
                    && (result.color_type != 3 || length / 3 <= (1u << result.bit_depth)),
                    ErrorCode::invalid_format, "Invalid PNG palette");
                palette = true;
            } else if (type == "IEND") {
                require(image_data && length == 0, ErrorCode::invalid_format, "Invalid PNG end chunk");
            } else if (type == "IHDR") {
                throw Error(ErrorCode::invalid_format, "Duplicate PNG header chunk");
            } else if ((fields[4] & 0x20u) == 0) {
                throw Error(ErrorCode::unsupported, "Unknown critical PNG chunk");
            }
        }

        auto crc = update_crc(0xffffffffu, std::span(fields).subspan(4));
        visit_blocks(source, chunk.data, stop, [&](auto bytes) { crc = update_crc(crc, bytes); });
        const auto expected = record<4>(source, available, position - 4);
        require((crc ^ 0xffffffffu) == be32(expected.data()), ErrorCode::integrity, "PNG chunk CRC mismatch");
        result.chunks.push_back(chunk);
        if (type == "IEND") {
            result.bytes = {available.offset, position - available.offset};
            return result;
        }
    }
}

BmpInfo inspect_bmp(const ByteSource& source, Range available) {
    check_range(source, available);
    const auto header = record<54>(source, available, available.offset);
    require(is(header.data(), "BM"), ErrorCode::invalid_format, "BMP signature missing");
    const auto file_size = le32(header.data() + 2);
    const auto pixel_offset = le32(header.data() + 10);
    const auto dib_size = le32(header.data() + 14);
    const auto width = std::bit_cast<std::int32_t>(le32(header.data() + 18));
    const auto height = std::bit_cast<std::int32_t>(le32(header.data() + 22));
    const auto bits = le16(header.data() + 28);
    require(dib_size == 40 || dib_size == 108 || dib_size == 124, ErrorCode::unsupported,
        "Unsupported BMP DIB header");
    require(le32(header.data() + 30) == 0 && (bits == 24 || bits == 32),
        ErrorCode::unsupported, "Only uncompressed 24/32-bit BMP is supported");
    require(width > 0 && height != 0 && le16(header.data() + 26) == 1
        && pixel_offset >= 14 + dib_size && pixel_offset <= file_size,
        ErrorCode::invalid_format, "Invalid BMP dimensions or pixel offset");
    const Range bytes{available.offset, file_size};
    check_record(available, bytes);
    const auto rows = static_cast<std::uint32_t>(height < 0 ? -std::int64_t{height} : height);
    const Offset stride = ((static_cast<Offset>(width) * bits + 31) / 32) * 4;
    const Range pixels{available.offset + pixel_offset, multiply(rows, stride)};
    require(bytes.contains(pixels), ErrorCode::invalid_format, "BMP pixels exceed declared file size");
    return {bytes, pixels, static_cast<std::uint32_t>(width), rows, stride, bits, height < 0};
}

WaveInfo inspect_wave(const ByteSource& source, Range available, ParseLimits limits, std::stop_token stop) {
    check_range(source, available);
    check_stop(stop);
    const auto header = record<12>(source, available, available.offset);
    require(is(header.data(), "RIFF") && is(header.data() + 8, "WAVE"),
        ErrorCode::invalid_format, "RIFF/WAVE header missing");
    const auto length = 8ull + le32(header.data() + 4);
    require(length >= header.size(), ErrorCode::invalid_format, "Invalid RIFF size");
    WaveInfo result{};
    result.bytes = {available.offset, length};
    check_record(available, result.bytes);
    check_validation_offset(available.offset + length, available.offset, limits);
    const auto end = available.offset + length;
    bool format = false;
    bool data = false;
    for (Offset position = available.offset + header.size(); position < end;) {
        check_stop(stop);
        check_record_limit(result.chunks.size(), limits);
        const auto fields = record<8>(source, result.bytes, position);
        const auto size = le32(fields.data() + 4);
        const Chunk chunk{string_bytes(fields.data(), 4), {position, 8ull + size + (size & 1u)},
            {position + 8, size}};
        check_record(result.bytes, chunk.record);
        if (chunk.type == "fmt ") {
            require(!format, ErrorCode::invalid_format, "Duplicate WAVE format chunk");
            const auto params = record<16>(source, chunk.data, chunk.data.offset);
            result.codec = le16(params.data());
            result.channels = le16(params.data() + 2);
            result.sample_rate = le32(params.data() + 4);
            result.block_alignment = le16(params.data() + 12);
            result.bits_per_sample = le16(params.data() + 14);
            require(result.channels > 0 && result.sample_rate > 0 && result.block_alignment > 0,
                ErrorCode::invalid_format, "Invalid WAVE format parameters");
            format = true;
        } else if (chunk.type == "data") {
            require(format && !data, ErrorCode::invalid_format, "Unexpected WAVE data chunk");
            result.samples = chunk.data;
            data = true;
        }
        result.chunks.push_back(chunk);
        position += chunk.record.length;
    }
    require(format && data, ErrorCode::invalid_format, "WAVE format or data chunk missing");
    if (result.codec == 1) {
        const auto expected = std::uint32_t{result.channels} * ((result.bits_per_sample + 7u) / 8u);
        require(expected == result.block_alignment && result.samples.length % expected == 0,
            ErrorCode::invalid_format, "Invalid PCM frame alignment");
    }
    return result;
}

} // namespace cybinarylab
