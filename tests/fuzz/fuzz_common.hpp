#pragma once

// Shared helpers for the CyBinaryLab fuzz harnesses.
//
// Contract of every harness: expected rejections are thrown as cybinarylab::Error and are
// swallowed here. Anything else (another exception type, a crash, a sanitizer report, a hang,
// or a violated invariant reported through expect()) is a finding.

#include <cybinarylab/formats.hpp>
#include <cybinarylab/source.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <span>

namespace cybinarylab::fuzz {

// Small limits keep each input fast. Inputs are at most a few hundred KiB in practice.
inline constexpr std::size_t max_records = 64;
inline constexpr Offset max_validation_bytes = 1ull << 20;
inline constexpr Offset max_member_bytes = 1ull << 20;

inline ParseLimits parse_limits() {
    ParseLimits limits;
    limits.max_records = max_records;
    limits.max_validation_bytes = max_validation_bytes;
    return limits;
}

inline std::span<const std::uint8_t> input(const std::uint8_t* data, std::size_t size) {
    return size == 0 ? std::span<const std::uint8_t>{} : std::span<const std::uint8_t>(data, size);
}

// Runs call and swallows only the engine's documented error type.
template<class Call>
bool guard(Call&& call) {
    try {
        call();
        return true;
    } catch (const cybinarylab::Error&) {
        return false;
    }
}

[[noreturn]] inline void violation(const char* what) {
    std::fprintf(stderr, "==CyBinaryLab fuzz== invariant violated: %s\n", what);
    std::fflush(stderr);
    std::abort();
}

inline void expect(bool condition, const char* what) {
    if (!condition) violation(what);
}

inline void expect_inside(const ByteSource& source, Range range, const char* what) {
    expect(source.extent().contains(range), what);
}

} // namespace cybinarylab::fuzz
