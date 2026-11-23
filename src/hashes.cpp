#include <cybinarylab/hashes.hpp>

#include "detail.hpp"

#include <picosha2.h>

#include <bit>
#include <cstring>

namespace cybinarylab {
namespace {

using namespace detail;

std::string hex_digest(std::span<const std::uint8_t> bytes) {
    constexpr std::string_view digits = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (const auto byte : bytes) {
        out.push_back(digits[byte >> 4]);
        out.push_back(digits[byte & 15]);
    }
    return out;
}

// Both hashes share the Merkle-Damgard padding over 64-byte blocks; only the
// length's byte order and the compression function differ.
template<class Derived>
class BlockHash {
public:
    void update(std::span<const std::uint8_t> bytes) {
        total_ += bytes.size();
        std::size_t i = 0;
        while (i < bytes.size()) {
            if (used_ == 0 && bytes.size() - i >= 64) {
                static_cast<Derived*>(this)->compress(bytes.data() + i);
                i += 64;
                continue;
            }
            block_[used_++] = bytes[i++];
            if (used_ == 64) {
                static_cast<Derived*>(this)->compress(block_.data());
                used_ = 0;
            }
        }
    }

protected:
    void pad(bool big_endian_length) {
        const auto bits = total_ * 8;
        const std::uint8_t one = 0x80;
        update({&one, 1});
        const std::uint8_t zero = 0;
        while (used_ != 56) update({&zero, 1});
        std::array<std::uint8_t, 8> length{};
        for (int i = 0; i < 8; ++i) {
            const auto shift = 8 * (big_endian_length ? 7 - i : i);
            length[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(bits >> shift);
        }
        update(length);
    }

private:
    std::array<std::uint8_t, 64> block_{};
    std::size_t used_{};
    std::uint64_t total_{};
};

class Md5 final : public BlockHash<Md5> {
public:
    void compress(const std::uint8_t* block) {
        static constexpr std::array<std::uint32_t, 64> k = [] {
            std::array<std::uint32_t, 64> table{
                0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
                0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
                0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
                0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
                0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
                0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
                0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
                0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
            return table;
        }();
        static constexpr std::array<int, 64> r{7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
            5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
            4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
            6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};
        std::array<std::uint32_t, 16> m{};
        for (std::size_t i = 0; i < 16; ++i) m[i] = le32(block + 4 * i);
        auto a = state_[0], b = state_[1], c = state_[2], d = state_[3];
        for (std::size_t i = 0; i < 64; ++i) {
            std::uint32_t f{};
            std::size_t g{};
            if (i < 16) {
                f = (b & c) | (~b & d);
                g = i;
            } else if (i < 32) {
                f = (d & b) | (~d & c);
                g = (5 * i + 1) % 16;
            } else if (i < 48) {
                f = b ^ c ^ d;
                g = (3 * i + 5) % 16;
            } else {
                f = c ^ (b | ~d);
                g = (7 * i) % 16;
            }
            const auto next = d;
            d = c;
            c = b;
            b = b + std::rotl(a + f + k[i] + m[g], r[i]);
            a = next;
        }
        state_[0] += a;
        state_[1] += b;
        state_[2] += c;
        state_[3] += d;
    }

    std::string finish() {
        pad(false);
        std::array<std::uint8_t, 16> out{};
        for (std::size_t i = 0; i < 4; ++i) {
            for (std::size_t j = 0; j < 4; ++j) out[4 * i + j] = static_cast<std::uint8_t>(state_[i] >> (8 * j));
        }
        return hex_digest(out);
    }

private:
    std::array<std::uint32_t, 4> state_{0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476};
};

class Sha1 final : public BlockHash<Sha1> {
public:
    void compress(const std::uint8_t* block) {
        std::array<std::uint32_t, 80> w{};
        for (std::size_t i = 0; i < 16; ++i) w[i] = be32(block + 4 * i);
        for (std::size_t i = 16; i < 80; ++i) w[i] = std::rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        auto a = state_[0], b = state_[1], c = state_[2], d = state_[3], e = state_[4];
        for (std::size_t i = 0; i < 80; ++i) {
            std::uint32_t f{}, k{};
            if (i < 20) {
                f = (b & c) | (~b & d);
                k = 0x5a827999;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ed9eba1;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8f1bbcdc;
            } else {
                f = b ^ c ^ d;
                k = 0xca62c1d6;
            }
            const auto next = std::rotl(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = std::rotl(b, 30);
            b = a;
            a = next;
        }
        state_[0] += a;
        state_[1] += b;
        state_[2] += c;
        state_[3] += d;
        state_[4] += e;
    }

    std::string finish() {
        pad(true);
        std::array<std::uint8_t, 20> out{};
        for (std::size_t i = 0; i < 5; ++i) {
            for (std::size_t j = 0; j < 4; ++j) out[4 * i + j] = static_cast<std::uint8_t>(state_[i] >> (24 - 8 * j));
        }
        return hex_digest(out);
    }

private:
    std::array<std::uint32_t, 5> state_{0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};
};

} // namespace

Digests digests(const ByteSource& source, Range range, std::stop_token stop) {
    Md5 md5;
    Sha1 sha1;
    picosha2::hash256_one_by_one sha256;
    visit_blocks(source, range, stop, [&](auto bytes) {
        md5.update(bytes);
        sha1.update(bytes);
        sha256.process(bytes.begin(), bytes.end());
    });
    sha256.finish();
    return {md5.finish(), sha1.finish(), picosha2::get_hash_hex_string(sha256)};
}

} // namespace cybinarylab
