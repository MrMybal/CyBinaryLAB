#pragma once

#include <cybinarylab/source.hpp>

#include <optional>
#include <string_view>

namespace cybinarylab {

struct ParseLimits {
    std::size_t max_records{16'384};
    Offset max_validation_bytes{512ull * 1024 * 1024};
};

struct Chunk {
    std::string type;
    Range record;
    Range data;
};

struct PngInfo {
    Range bytes;
    std::uint32_t width{};
    std::uint32_t height{};
    std::uint8_t bit_depth{};
    std::uint8_t color_type{};
    bool interlaced{};
    std::vector<Chunk> chunks;
};

struct BmpInfo {
    Range bytes;
    Range pixels;
    std::uint32_t width{};
    std::uint32_t height{};
    Offset row_stride{};
    std::uint16_t bits_per_pixel{};
    bool top_down{};
};

struct WaveInfo {
    Range bytes;
    Range samples;
    std::uint16_t codec{};
    std::uint16_t channels{};
    std::uint32_t sample_rate{};
    std::uint16_t bits_per_sample{};
    std::uint16_t block_alignment{};
    std::vector<Chunk> chunks;
};

enum class OfficePackageHint { none, word, spreadsheet, presentation };

struct ZipEntry {
    std::string name; // Raw name bytes as stored in the central directory.
    Range local_record;
    Range compressed;
    Offset uncompressed_size{};
    std::uint32_t crc32{};
    std::uint16_t method{};
    std::uint16_t flags{};
    bool zip64{};
    Range central_record;
};

struct ZipInfo {
    Range bytes;
    Range central_directory;
    OfficePackageHint office_hint{};
    std::vector<ZipEntry> entries;
    bool zip64{};
    Range end_record;
};

[[nodiscard]] CYBINARYLAB_EXPORT PngInfo inspect_png(
    const ByteSource& source, Range available, ParseLimits limits = {}, std::stop_token stop = {});
[[nodiscard]] CYBINARYLAB_EXPORT BmpInfo inspect_bmp(const ByteSource& source, Range available);
[[nodiscard]] CYBINARYLAB_EXPORT WaveInfo inspect_wave(
    const ByteSource& source, Range available, ParseLimits limits = {}, std::stop_token stop = {});

// The EOCD position is an absolute offset in source, including for embedded ZIPs.
[[nodiscard]] CYBINARYLAB_EXPORT ZipInfo inspect_zip_at_end_record(
    const ByteSource& source, Range available, Offset end_record,
    ParseLimits limits = {}, std::stop_token stop = {});
// Inspects a ZIP whose first local record begins at available.offset.
[[nodiscard]] CYBINARYLAB_EXPORT ZipInfo inspect_zip(
    const ByteSource& source, Range available, ParseLimits limits = {}, std::stop_token stop = {});
// Returns a complete, CRC-checked member. The caller chooses where to save it.
[[nodiscard]] CYBINARYLAB_EXPORT Bytes read_zip_entry(
    const ByteSource& source, const ZipEntry& entry, Offset max_bytes, std::stop_token stop = {});
// Streams a member with bounded memory. Keep the destination staged until this returns successfully.
CYBINARYLAB_EXPORT void copy_zip_entry(
    const ByteSource& source, const ZipEntry& entry, std::ostream& destination, Offset max_bytes,
    std::stop_token stop = {});
CYBINARYLAB_EXPORT void verify_zip_entry(
    const ByteSource& source, const ZipEntry& entry, Offset max_bytes, std::stop_token stop = {});

} // namespace cybinarylab
