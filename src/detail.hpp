#pragma once

#include <cybinarylab/source.hpp>

#include <algorithm>
#include <array>
#include <limits>
#include <string_view>

namespace cybinarylab::detail {

constexpr std::size_t block_size = 64 * 1024;

inline void require(bool condition, ErrorCode error, const char* message) {
    if (!condition) {
        throw Error(error, message);
    }
}

inline void check_stop(std::stop_token stop) {
    require(!stop.stop_requested(), ErrorCode::cancelled, "Operation cancelled");
}

inline void check_range(const ByteSource& source, Range range) {
    require(source.extent().contains(range), ErrorCode::invalid_argument, "Range outside source");
}

inline void check_record(Range available, Range record) {
    require(available.contains(record), ErrorCode::truncated, "Record outside available bytes");
}

inline std::size_t sized(Offset length, Offset limit) {
    require(length <= limit && length <= std::numeric_limits<std::size_t>::max(),
        ErrorCode::limit_exceeded, "Byte or sample limit exceeded");
    return static_cast<std::size_t>(length);
}

inline Offset multiply(Offset a, Offset b) {
    require(b == 0 || a <= std::numeric_limits<Offset>::max() / b,
        ErrorCode::limit_exceeded, "Size overflow");
    return a * b;
}

template<std::size_t Size>
std::array<std::uint8_t, Size> record(const ByteSource& source, Range available, Offset offset) {
    check_record(available, {offset, Size});
    std::array<std::uint8_t, Size> bytes{};
    source.read(offset, bytes);
    return bytes;
}

inline std::uint16_t le16(const std::uint8_t* bytes) {
    return static_cast<std::uint16_t>(bytes[0] | (std::uint16_t{bytes[1]} << 8));
}

inline std::uint32_t le32(const std::uint8_t* bytes) {
    return bytes[0] | (std::uint32_t{bytes[1]} << 8) |
        (std::uint32_t{bytes[2]} << 16) | (std::uint32_t{bytes[3]} << 24);
}

inline std::uint64_t le64(const std::uint8_t* bytes) {
    return le32(bytes) | (std::uint64_t{le32(bytes + 4)} << 32);
}

inline std::uint32_t be32(const std::uint8_t* bytes) {
    return (std::uint32_t{bytes[0]} << 24) | (std::uint32_t{bytes[1]} << 16) |
        (std::uint32_t{bytes[2]} << 8) | bytes[3];
}

inline bool is(const std::uint8_t* data, std::string_view pattern) {
    return std::equal(pattern.begin(), pattern.end(), data,
        [](char a, std::uint8_t b) { return static_cast<std::uint8_t>(a) == b; });
}

inline std::string string_bytes(const std::uint8_t* bytes, std::size_t size) {
    return {reinterpret_cast<const char*>(bytes), size};
}

template<class Visitor>
void visit_blocks(const ByteSource& source, Range range, std::stop_token stop, Visitor visitor) {
    check_range(source, range);
    check_stop(stop);
    Bytes buffer(static_cast<std::size_t>(std::min<Offset>(block_size, range.length)));
    while (range.length != 0) {
        check_stop(stop);
        auto bytes = std::span(buffer).first(static_cast<std::size_t>(
            std::min<Offset>(buffer.size(), range.length)));
        source.read(range.offset, bytes);
        visitor(std::span<const std::uint8_t>(bytes));
        range.offset += bytes.size();
        range.length -= bytes.size();
    }
}

inline constexpr auto crc_table = [] {
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t i = 0; i < table.size(); ++i) {
        auto crc = i;
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
        }
        table[i] = crc;
    }
    return table;
}();

inline std::uint32_t update_crc(std::uint32_t crc, std::span<const std::uint8_t> bytes) {
    for (const auto byte : bytes) {
        crc = crc_table[(crc ^ byte) & 0xffu] ^ (crc >> 8);
    }
    return crc;
}

Bytes inflate(std::span<const std::uint8_t> compressed, std::size_t size, bool zlib_header);

} // namespace cybinarylab::detail
