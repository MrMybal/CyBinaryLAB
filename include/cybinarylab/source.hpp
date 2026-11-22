#pragma once

#include <cybinarylab/export.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <memory>
#include <span>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <vector>

namespace cybinarylab {

using Offset = std::uint64_t;
using Bytes = std::vector<std::uint8_t>;

enum class ByteOrder { little_endian, big_endian };

struct Range {
    Offset offset{};
    Offset length{};

    bool operator==(const Range&) const = default;
    [[nodiscard]] constexpr bool contains(Range other) const noexcept {
        if (other.offset < offset) {
            return false;
        }
        const auto relative = other.offset - offset;
        return relative <= length && other.length <= length - relative;
    }
};

enum class ErrorCode {
    invalid_argument, io, invalid_format, truncated, unsupported, limit_exceeded,
    cancelled, integrity, password_required, timeout, backend_failed
};

class CYBINARYLAB_EXPORT Error : public std::runtime_error {
public:
    Error(ErrorCode code, const std::string& message);
    [[nodiscard]] ErrorCode code() const noexcept;

private:
    ErrorCode code_;
};

// A stable, random-access source. read() fills the complete destination or throws.
class CYBINARYLAB_EXPORT ByteSource {
public:
    virtual ~ByteSource() = default;
    [[nodiscard]] virtual Offset size() const noexcept = 0;
    virtual void read(Offset offset, std::span<std::uint8_t> destination) const = 0;
    [[nodiscard]] Range extent() const noexcept { return {0, size()}; }
};

// The caller keeps the underlying bytes alive and immutable for this view.
class CYBINARYLAB_EXPORT MemorySource final : public ByteSource {
public:
    explicit MemorySource(std::span<const std::uint8_t> bytes) noexcept;
    [[nodiscard]] Offset size() const noexcept override;
    void read(Offset offset, std::span<std::uint8_t> destination) const override;

private:
    std::span<const std::uint8_t> bytes_;
};

class CYBINARYLAB_EXPORT FileSource final : public ByteSource {
public:
    explicit FileSource(const std::filesystem::path& path);
    ~FileSource() override;
    [[nodiscard]] Offset size() const noexcept override;
    void read(Offset offset, std::span<std::uint8_t> destination) const override;

private:
    struct State;
    std::unique_ptr<State> state_;
};

// Offsets reported when analyzing a slice are relative to the slice.
class CYBINARYLAB_EXPORT SliceSource final : public ByteSource {
public:
    SliceSource(const ByteSource& parent, Range range);
    [[nodiscard]] Offset size() const noexcept override;
    void read(Offset offset, std::span<std::uint8_t> destination) const override;
    [[nodiscard]] const ByteSource& parent() const noexcept { return parent_; }
    [[nodiscard]] Range parent_range() const noexcept { return range_; }

private:
    const ByteSource& parent_;
    Range range_;
};

[[nodiscard]] CYBINARYLAB_EXPORT Bytes read_bytes(
    const ByteSource& source, Range range, Offset max_bytes);
[[nodiscard]] CYBINARYLAB_EXPORT std::string sha256(
    const ByteSource& source, Range range, std::stop_token stop = {});
CYBINARYLAB_EXPORT void copy_bytes(
    const ByteSource& source, Range range, std::ostream& destination, std::stop_token stop = {});

} // namespace cybinarylab
