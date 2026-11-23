#pragma once

#include <cybinarylab/source.hpp>

#include <optional>
#include <string>
#include <vector>

namespace cybinarylab {

// ---- Partition tables --------------------------------------------------------------------------

enum class PartitionScheme { mbr, gpt };

struct Partition {
    std::size_t index{};      // 1-based, in table order (logical MBR partitions follow the primary ones).
    Range bytes;              // Source coordinates, clipped to the available range.
    std::uint64_t first_lba{};
    std::uint64_t sectors{};
    std::string type;         // MBR type byte as "0x07", or the GPT type GUID.
    std::string description;  // Known type name, such as "NTFS/exFAT" or "EFI system".
    std::string name;         // GPT partition name.
    bool bootable{};
    bool logical{};           // Inside an MBR extended partition.
    bool truncated{};         // The table points past the available bytes.
};

struct PartitionTable {
    PartitionScheme scheme{};
    std::uint32_t sector_size{512};
    std::string disk_guid;    // GPT only.
    std::vector<Partition> partitions;
};

// Reads an MBR (with extended partitions) or a GPT whose header and entry array pass their
// CRC checks. Returns nullopt when available.offset holds no partition table.
[[nodiscard]] CYBINARYLAB_EXPORT std::optional<PartitionTable> inspect_partitions(
    const ByteSource& source, Range available, std::uint32_t sector_size = 512, std::stop_token stop = {});

// ---- FAT file systems --------------------------------------------------------------------------

struct FatEntry {
    std::string path;         // UTF-8, '/' separated, from the volume root.
    std::string name;
    bool directory{};
    bool deleted{};           // Directory entry marked free; its data may have been overwritten.
    std::uint8_t attributes{};
    Offset size{};
    std::uint32_t first_cluster{};
    std::uint32_t modified_dos{}; // DOS date in the high half, time in the low half.
    std::uint32_t created_dos{};
    std::vector<Range> extents;   // Data in source coordinates, in file order, up to `size` bytes.
    bool chain_complete{true};    // False when the cluster chain ended early or looped.
};

struct FatVolume {
    std::string kind;         // "FAT12", "FAT16" or "FAT32".
    std::string label;
    std::string oem;
    Range bytes;
    std::uint32_t bytes_per_sector{};
    std::uint32_t bytes_per_cluster{};
    std::uint64_t clusters{};
    std::vector<FatEntry> entries; // Depth-first; deleted entries included.
    bool complete{true};      // False when an entry or depth limit stopped the walk.
};

struct FatLimits {
    std::size_t max_entries{65'536};
    std::size_t max_depth{32};
    std::size_t max_chain{1u << 22}; // Clusters followed per chain.
};

// Reads the boot sector at volume.offset and walks every directory, keeping deleted entries.
// Deleted files get their first cluster run as a best-effort extent (classic undelete).
[[nodiscard]] CYBINARYLAB_EXPORT FatVolume inspect_fat(
    const ByteSource& source, Range volume, FatLimits limits = {}, std::stop_token stop = {});

} // namespace cybinarylab
