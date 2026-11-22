#include <cybinarylab/hex.hpp>

#include "detail.hpp"

#include <bit>
#include <ranges>

namespace cybinarylab {
namespace {

using namespace detail;

constexpr std::size_t max_pattern_size = 64 * 1024;

bool ascii_space(char c) {
    return c == ' ' || (c >= '\t' && c <= '\r');
}

std::uint8_t hex_nibble(char c) {
    if (c >= '0' && c <= '9') return static_cast<std::uint8_t>(c - '0');
    if (c >= 'A' && c <= 'F') return static_cast<std::uint8_t>(c - 'A' + 10);
    if (c >= 'a' && c <= 'f') return static_cast<std::uint8_t>(c - 'a' + 10);
    throw Error(ErrorCode::invalid_argument, "Expected a hexadecimal digit or '?'");
}

bool matches(std::uint8_t byte, HexByte term) {
    return ((byte ^ term.value) & term.mask) == 0;
}

std::uint64_t integer_bits(const ByteSource& source, Range range, ByteOrder order) {
    check_range(source, range);
    require(range.length >= 1 && range.length <= 8, ErrorCode::invalid_argument,
        "Integer width must be between one and eight bytes");
    require(order == ByteOrder::little_endian || order == ByteOrder::big_endian,
        ErrorCode::invalid_argument, "Invalid byte order");
    std::array<std::uint8_t, 8> buffer{};
    const auto bytes = std::span(buffer).first(static_cast<std::size_t>(range.length));
    source.read(range.offset, bytes);
    std::uint64_t bits = 0;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        const auto index = order == ByteOrder::big_endian ? i : bytes.size() - 1 - i;
        bits = (bits << 8) | bytes[index];
    }
    return bits;
}

void append_utf8(std::string& text, std::uint32_t scalar) {
    const auto continuation = [&](unsigned shift) { return static_cast<char>(0x80u | ((scalar >> shift) & 0x3fu)); };
    if (scalar <= 0x7fu) {
        text.push_back(static_cast<char>(scalar));
    } else if (scalar <= 0x7ffu) {
        text.push_back(static_cast<char>(0xc0u | (scalar >> 6)));
        text.push_back(continuation(0));
    } else if (scalar <= 0xffffu) {
        text.push_back(static_cast<char>(0xe0u | (scalar >> 12)));
        text.push_back(continuation(6));
        text.push_back(continuation(0));
    } else {
        text.push_back(static_cast<char>(0xf0u | (scalar >> 18)));
        text.push_back(continuation(12));
        text.push_back(continuation(6));
        text.push_back(continuation(0));
    }
}

void replace(TextValue& value, Range bytes) {
    append_utf8(value.utf8, 0xfffdu);
    value.invalid_sequences.push_back(bytes);
}

std::size_t utf8_width(std::uint8_t byte) {
    if (byte <= 0x7f) return 1;
    if (byte >= 0xc2 && byte <= 0xdf) return 2;
    if (byte >= 0xe0 && byte <= 0xef) return 3;
    if (byte >= 0xf0 && byte <= 0xf4) return 4;
    return 0;
}

bool utf8_continuation(std::uint8_t lead, std::uint8_t byte, std::size_t index) {
    if ((byte & 0xc0u) != 0x80u) return false;
    if (index != 1) return true;
    // The second byte restricts overlong forms, surrogates and values beyond U+10FFFF.
    return (lead != 0xe0 || byte >= 0xa0) && (lead != 0xed || byte <= 0x9f)
        && (lead != 0xf0 || byte >= 0x90) && (lead != 0xf4 || byte <= 0x8f);
}

bool leading_surrogate(std::uint16_t unit) {
    return unit >= 0xd800 && unit <= 0xdbff;
}

bool trailing_surrogate(std::uint16_t unit) {
    return unit >= 0xdc00 && unit <= 0xdfff;
}

} // namespace

HexPattern parse_hex_pattern(std::string_view text) {
    HexPattern pattern;
    for (std::size_t position = 0; position < text.size();) {
        if (ascii_space(text[position])) {
            ++position;
            continue;
        }
        require(text.size() - position >= 2, ErrorCode::invalid_argument, "Incomplete hexadecimal byte");
        require(pattern.size() < max_pattern_size, ErrorCode::limit_exceeded, "Hexadecimal pattern is too long");
        const auto high = text[position];
        const auto low = text[position + 1];
        const auto value = static_cast<std::uint8_t>((high == '?' ? 0 : hex_nibble(high) << 4)
            | (low == '?' ? 0 : hex_nibble(low)));
        const auto mask = static_cast<std::uint8_t>((high == '?' ? 0 : 0xf0) | (low == '?' ? 0 : 0x0f));
        pattern.push_back({value, mask});
        position += 2;
    }
    require(!pattern.empty(), ErrorCode::invalid_argument, "Hexadecimal pattern is empty");
    return pattern;
}

HexSearchResult find_hex(const ByteSource& source, Range range, std::span<const HexByte> pattern,
    HexSearchOptions options, std::stop_token stop) {
    check_range(source, range);
    check_stop(stop);
    require(!pattern.empty(), ErrorCode::invalid_argument, "Hexadecimal pattern is empty");
    require(pattern.size() <= max_pattern_size, ErrorCode::limit_exceeded, "Hexadecimal pattern is too long");
    HexSearchResult result;
    if (pattern.size() > range.length) return result;

    // The pivot is the last constrained byte. Its masked Horspool table preserves
    // overlaps, including patterns with wildcard bytes before or after the pivot.
    std::size_t pivot = pattern.size() - 1;
    while (pivot > 0 && pattern[pivot].mask == 0) --pivot;
    std::array<std::size_t, 256> shifts{};
    shifts.fill(pivot + 1);
    std::vector<std::size_t> tests;
    for (std::size_t i = 0; i < pivot; ++i) {
        if ((i & 0xfffu) == 0) check_stop(stop);
        const auto byte = pattern[i];
        if (byte.mask != 0) tests.push_back(i);
        if (byte.mask == 0) {
            shifts.fill(pivot - i);
        } else if (byte.mask == 0xff) {
            shifts[byte.value] = pivot - i;
        } else {
            for (std::size_t value = 0; value < shifts.size(); ++value) {
                if (matches(static_cast<std::uint8_t>(value), byte)) shifts[value] = pivot - i;
            }
        }
    }

    const Offset starts = range.length - pattern.size() + 1;
    Bytes buffer(static_cast<std::size_t>(std::min<Offset>(block_size, starts)) + pattern.size() - 1);
    for (Offset scanned = 0; scanned < starts;) {
        check_stop(stop);
        const auto count = static_cast<std::size_t>(std::min<Offset>(block_size, starts - scanned));
        const auto window = std::span(buffer).first(count + pattern.size() - 1);
        const auto offset = range.offset + scanned;
        source.read(offset, window);
        std::size_t next_cancel_check = 0;
        for (std::size_t i = 0; i < count;) {
            if (i >= next_cancel_check) {
                check_stop(stop);
                next_cancel_check = i + 4096;
            }
            const auto value = window[i + pivot];
            if (matches(value, pattern[pivot]) && std::ranges::all_of(tests, [&](std::size_t index) {
                    return matches(window[i + index], pattern[index]);
                })) {
                if (result.hits.size() == options.max_hits) {
                    result.complete = false;
                    return result;
                }
                result.hits.push_back({offset + i, pattern.size()});
            }
            i += shifts[value];
        }
        scanned += count;
    }
    return result;
}

IntegerValue inspect_integer(const ByteSource& source, Range range, ByteOrder order) {
    const auto raw = integer_bits(source, range, order);
    const auto width = static_cast<unsigned>(range.length * 8);
    auto signed_bits = raw;
    if (width < 64 && (raw & (std::uint64_t{1} << (width - 1))) != 0) {
        signed_bits |= std::numeric_limits<std::uint64_t>::max() << width;
    }
    return {raw, std::bit_cast<std::int64_t>(signed_bits)};
}

FloatingValue inspect_float(const ByteSource& source, Range range, ByteOrder order) {
    static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
    static_assert(sizeof(double) == 8 && std::numeric_limits<double>::is_iec559);
    require(range.length == 4 || range.length == 8, ErrorCode::invalid_argument,
        "IEEE 754 width must be four or eight bytes");
    const auto raw = integer_bits(source, range, order);
    // Quiet signaling NaNs for display while retaining every original bit.
    if (range.length == 4) {
        const bool nan = (raw & 0x7fffffffu) > 0x7f800000u;
        const auto bits = static_cast<std::uint32_t>(raw | (nan ? 0x00400000u : 0));
        return {static_cast<double>(std::bit_cast<float>(bits)), raw};
    }
    const bool nan = (raw & 0x7fffffffffffffffull) > 0x7ff0000000000000ull;
    return {std::bit_cast<double>(raw | (nan ? 0x0008000000000000ull : 0)), raw};
}

TextValue inspect_text(const ByteSource& source, Range range, TextEncoding encoding, Offset max_bytes,
    std::stop_token stop) {
    check_stop(stop);
    require(encoding == TextEncoding::ascii || encoding == TextEncoding::utf8
        || encoding == TextEncoding::utf16_le || encoding == TextEncoding::utf16_be,
        ErrorCode::invalid_argument, "Invalid text encoding");
    const auto bytes = read_bytes(source, range, max_bytes);
    TextValue result;
    result.utf8.reserve(bytes.size());
    const auto unit = [&](std::size_t position) {
        if (encoding == TextEncoding::utf16_le) return le16(bytes.data() + position);
        return static_cast<std::uint16_t>((std::uint16_t{bytes[position]} << 8) | bytes[position + 1]);
    };
    std::size_t next_cancel_check = 0;
    for (std::size_t i = 0; i < bytes.size();) {
        if (i >= next_cancel_check) {
            check_stop(stop);
            next_cancel_check = i + std::min<std::size_t>(4096, bytes.size() - i);
        }
        const auto offset = range.offset + i;
        if (encoding == TextEncoding::ascii) {
            if (bytes[i] <= 0x7f) result.utf8.push_back(static_cast<char>(bytes[i]));
            else replace(result, {offset, 1});
            ++i;
        } else if (encoding == TextEncoding::utf8) {
            const auto lead = bytes[i];
            const auto width = utf8_width(lead);
            std::size_t prefix = 1;
            while (prefix < width && prefix < bytes.size() - i && utf8_continuation(lead, bytes[i + prefix], prefix)) {
                ++prefix;
            }
            if (width == prefix) result.utf8.append(reinterpret_cast<const char*>(bytes.data() + i), prefix);
            else replace(result, {offset, prefix});
            i += prefix;
        } else {
            if (bytes.size() - i < 2) {
                replace(result, {offset, 1});
                break;
            }
            const auto first = unit(i);
            if (!leading_surrogate(first) && !trailing_surrogate(first)) {
                append_utf8(result.utf8, first);
            } else if (leading_surrogate(first) && bytes.size() - i >= 4 && trailing_surrogate(unit(i + 2))) {
                const auto second = unit(i + 2);
                const auto scalar = 0x10000u + ((std::uint32_t{first} - 0xd800u) << 10)
                    + (std::uint32_t{second} - 0xdc00u);
                append_utf8(result.utf8, scalar);
                i += 4;
                continue;
            } else {
                replace(result, {offset, 2});
            }
            i += 2;
        }
    }
    check_stop(stop);
    return result;
}

} // namespace cybinarylab
