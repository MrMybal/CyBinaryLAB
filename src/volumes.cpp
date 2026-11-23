#include <cybinarylab/volumes.hpp>

#include "detail.hpp"

#include <cstdio>
#include <map>
#include <set>
#include <unordered_map>

namespace cybinarylab {
namespace {

using namespace detail;

std::uint32_t crc32(std::span<const std::uint8_t> bytes) {
    return update_crc(0xffffffffu, bytes) ^ 0xffffffffu;
}

std::string guid_text(const std::uint8_t* b) {
    char buffer[40];
    std::snprintf(buffer, sizeof(buffer), "%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
        le32(b), le16(b + 4), le16(b + 6), b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return buffer;
}

// UTF-16LE code units to UTF-8, stopping at the first NUL.
std::string utf16_text(const std::uint8_t* bytes, std::size_t units) {
    std::string out;
    for (std::size_t i = 0; i < units; ++i) {
        char32_t c = le16(bytes + 2 * i);
        if (c == 0) break;
        if (c >= 0xd800 && c < 0xdc00 && i + 1 < units) {
            const char32_t low = le16(bytes + 2 * (i + 1));
            if (low >= 0xdc00 && low < 0xe000) {
                c = 0x10000 + ((c - 0xd800) << 10) + (low - 0xdc00);
                ++i;
            }
        }
        if (c >= 0xd800 && c < 0xe000) c = 0xfffd;
        if (c < 0x80) out.push_back(static_cast<char>(c));
        else if (c < 0x800) {
            out.push_back(static_cast<char>(0xc0 | (c >> 6)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3f)));
        } else if (c < 0x10000) {
            out.push_back(static_cast<char>(0xe0 | (c >> 12)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3f)));
        } else {
            out.push_back(static_cast<char>(0xf0 | (c >> 18)));
            out.push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3f)));
        }
    }
    return out;
}

std::string trimmed(const std::uint8_t* bytes, std::size_t size) {
    std::string out(reinterpret_cast<const char*>(bytes), size);
    while (!out.empty() && (out.back() == ' ' || out.back() == '\0')) out.pop_back();
    for (auto& c : out) {
        if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) > 0x7e) c = '_';
    }
    return out;
}

const char* mbr_type(std::uint8_t type) {
    switch (type) {
    case 0x01: return "FAT12";
    case 0x04: case 0x06: case 0x0e: return "FAT16";
    case 0x0b: case 0x0c: return "FAT32";
    case 0x07: return "NTFS/exFAT";
    case 0x05: case 0x0f: case 0x85: return "Extended";
    case 0x11: case 0x14: case 0x16: case 0x1b: case 0x1c: case 0x1e: return "Hidden FAT";
    case 0x17: return "Hidden NTFS";
    case 0x27: return "Windows recovery";
    case 0x82: return "Linux swap";
    case 0x83: return "Linux";
    case 0x8e: return "Linux LVM";
    case 0xa5: return "FreeBSD";
    case 0xa6: return "OpenBSD";
    case 0xa8: return "Apple UFS";
    case 0xaf: return "Apple HFS+";
    case 0xee: return "GPT protective";
    case 0xef: return "EFI system";
    case 0xfd: return "Linux RAID";
    default: return "";
    }
}

const char* gpt_type(const std::string& guid) {
    static const std::map<std::string, const char*> known{
        {"C12A7328-F81F-11D2-BA4B-00A0C93EC93B", "EFI system"},
        {"EBD0A0A2-B9E5-4433-87C0-68B6B72699C7", "Microsoft basic data"},
        {"E3C9E316-0B5C-4DB8-817D-F92DF00215AE", "Microsoft reserved"},
        {"DE94BBA4-06D1-4D40-A16A-BFD50179D6AC", "Windows recovery"},
        {"5808C8AA-7E8F-42E0-85D2-E1E90434CFB3", "Windows LDM metadata"},
        {"AF9B60A0-1431-4F62-BC68-3311714A69AD", "Windows LDM data"},
        {"0FC63DAF-8483-4772-8E79-3D69D8477DE4", "Linux file system"},
        {"0657FD6D-A4AB-43C4-84E5-0933C84B4F4F", "Linux swap"},
        {"E6D6D379-F507-44C2-A23C-238F2A3DF928", "Linux LVM"},
        {"A19D880F-05FC-4D3B-A006-743F0F84911E", "Linux RAID"},
        {"4F68BCE3-E8CD-4DB1-96E7-FBCAF984B709", "Linux root (x86-64)"},
        {"21686148-6449-6E6F-744E-656564454649", "BIOS boot"},
        {"7C3457EF-0000-11AA-AA11-00306543ECAC", "Apple APFS"},
        {"48465300-0000-11AA-AA11-00306543ECAC", "Apple HFS+"},
        {"516E7CB4-6ECF-11D6-8FF8-00022D09712B", "FreeBSD data"},
    };
    const auto found = known.find(guid);
    return found == known.end() ? "" : found->second;
}

// A volume boot record also ends with 55 AA: recognise the common ones so they are not
// mistaken for a partition table.
bool volume_boot_record(const std::array<std::uint8_t, 512>& sector) {
    if (is(sector.data() + 3, "NTFS    ") || is(sector.data() + 3, "EXFAT   ")) return true;
    if (is(sector.data() + 54, "FAT") || is(sector.data() + 82, "FAT32")) return true;
    return false;
}

Range clip(Range available, Offset offset, Offset length, bool& truncated) {
    truncated = false;
    const auto end = available.offset + available.length;
    if (offset >= end) {
        truncated = true;
        return {end, 0};
    }
    if (length > end - offset) {
        truncated = true;
        length = end - offset;
    }
    return {offset, length};
}

void add_mbr_partition(PartitionTable& table, Range available, std::uint64_t lba, std::uint64_t sectors,
    std::uint8_t type, bool bootable, bool logical) {
    Partition partition;
    partition.index = table.partitions.size() + 1;
    partition.first_lba = lba;
    partition.sectors = sectors;
    char code[8];
    std::snprintf(code, sizeof(code), "0x%02X", type);
    partition.type = code;
    partition.description = mbr_type(type);
    partition.bootable = bootable;
    partition.logical = logical;
    const auto offset = multiply(lba, table.sector_size);
    const auto length = multiply(sectors, table.sector_size);
    require(offset <= std::numeric_limits<Offset>::max() - available.offset, ErrorCode::invalid_format,
        "Partition offset overflow");
    partition.bytes = clip(available, available.offset + offset, length, partition.truncated);
    table.partitions.push_back(std::move(partition));
}

std::optional<PartitionTable> read_gpt(const ByteSource& source, Range available, std::uint32_t sector_size,
    std::stop_token stop) {
    if (available.length < Offset{sector_size} * 2) return std::nullopt;
    Bytes header(sector_size);
    source.read(available.offset + sector_size, header);
    if (!is(header.data(), "EFI PART")) return std::nullopt;
    const auto header_size = le32(header.data() + 12);
    require(header_size >= 92 && header_size <= sector_size, ErrorCode::invalid_format, "Invalid GPT header size");
    auto copy = Bytes(header.begin(), header.begin() + header_size);
    std::fill_n(copy.begin() + 16, 4, std::uint8_t{0});
    require(crc32(copy) == le32(header.data() + 16), ErrorCode::integrity, "GPT header CRC mismatch");
    const auto entries_lba = le64(header.data() + 72);
    const auto count = le32(header.data() + 80);
    const auto entry_size = le32(header.data() + 84);
    require(entry_size >= 128 && entry_size % 8 == 0 && entry_size <= 4096 && count <= 16'384,
        ErrorCode::invalid_format, "Invalid GPT entry array");
    const auto array_size = multiply(count, entry_size);
    require(array_size <= (4u << 20), ErrorCode::limit_exceeded, "GPT entry array too large");
    const auto array_offset = multiply(entries_lba, sector_size);
    check_record(available, {available.offset + array_offset, array_size});
    Bytes entries(static_cast<std::size_t>(array_size));
    source.read(available.offset + array_offset, entries);
    require(crc32(entries) == le32(header.data() + 88), ErrorCode::integrity, "GPT entry array CRC mismatch");

    PartitionTable table{PartitionScheme::gpt, sector_size, guid_text(header.data() + 56), {}};
    for (std::uint32_t i = 0; i < count; ++i) {
        check_stop(stop);
        const auto* entry = entries.data() + std::size_t{i} * entry_size;
        if (std::all_of(entry, entry + 16, [](std::uint8_t b) { return b == 0; })) continue;
        const auto first = le64(entry + 32);
        const auto last = le64(entry + 40);
        if (last < first) continue;
        Partition partition;
        partition.index = i + 1;
        partition.first_lba = first;
        partition.sectors = last - first + 1;
        partition.type = guid_text(entry);
        partition.description = gpt_type(partition.type);
        partition.name = utf16_text(entry + 56, 36);
        partition.bootable = (le64(entry + 48) & 4) != 0; // Legacy BIOS bootable.
        const auto offset = multiply(first, sector_size);
        const auto length = multiply(partition.sectors, sector_size);
        partition.bytes = clip(available, available.offset + std::min(offset, available.length), length, partition.truncated);
        if (offset > available.length) partition.truncated = true;
        table.partitions.push_back(std::move(partition));
    }
    return table;
}

} // namespace

std::optional<PartitionTable> inspect_partitions(const ByteSource& source, Range available, std::uint32_t sector_size,
    std::stop_token stop) {
    check_range(source, available);
    check_stop(stop);
    require(sector_size == 512 || sector_size == 1024 || sector_size == 2048 || sector_size == 4096,
        ErrorCode::invalid_argument, "Sector size must be 512, 1024, 2048 or 4096");
    if (available.length < 512) return std::nullopt;
    const auto mbr = record<512>(source, available, available.offset);
    if (mbr[510] != 0x55 || mbr[511] != 0xaa || volume_boot_record(mbr)) return std::nullopt;

    struct Entry {
        std::uint8_t status, type;
        std::uint32_t lba, sectors;
    };
    std::array<Entry, 4> primary{};
    bool any = false;
    for (std::size_t i = 0; i < 4; ++i) {
        const auto* entry = mbr.data() + 446 + 16 * i;
        primary[i] = {entry[0], entry[4], le32(entry + 8), le32(entry + 12)};
        if (primary[i].type == 0) continue;
        // A boot sector with code where the table would be fails these checks.
        if ((primary[i].status != 0 && primary[i].status != 0x80) || primary[i].lba == 0 || primary[i].sectors == 0) {
            return std::nullopt;
        }
        any = true;
    }
    if (!any) return std::nullopt;
    if (std::ranges::any_of(primary, [](const Entry& entry) { return entry.type == 0xee; })) {
        if (auto gpt = read_gpt(source, available, sector_size, stop)) return gpt;
    }

    PartitionTable table{PartitionScheme::mbr, sector_size, {}, {}};
    for (const auto& entry : primary) {
        if (entry.type == 0) continue;
        add_mbr_partition(table, available, entry.lba, entry.sectors, entry.type, entry.status == 0x80, false);
    }
    // Logical partitions: a chain of extended boot records inside the extended partition.
    for (const auto& entry : primary) {
        if (entry.type != 0x05 && entry.type != 0x0f && entry.type != 0x85) continue;
        const std::uint64_t base = entry.lba;
        std::uint64_t next = 0;
        std::set<std::uint64_t> seen;
        for (int hop = 0; hop < 128; ++hop) {
            check_stop(stop);
            const auto lba = base + next;
            if (!seen.insert(lba).second) break;
            const auto offset = multiply(lba, sector_size);
            if (offset > available.length || available.length - offset < 512) break;
            const auto ebr = record<512>(source, available, available.offset + offset);
            if (ebr[510] != 0x55 || ebr[511] != 0xaa) break;
            const auto* logical = ebr.data() + 446;
            const auto* link = ebr.data() + 462;
            if (logical[4] != 0 && le32(logical + 12) != 0) {
                add_mbr_partition(table, available, lba + le32(logical + 8), le32(logical + 12), logical[4],
                    logical[0] == 0x80, true);
            }
            if (link[4] == 0 || le32(link + 8) == 0) break;
            next = le32(link + 8);
        }
    }
    return table;
}

// ---- FAT ---------------------------------------------------------------------------------------

namespace {

class Fat {
public:
    Fat(const ByteSource& source, Range volume, FatVolume& out, const FatLimits& limits, std::stop_token stop)
        : source_(source), volume_(volume), out_(out), limits_(limits), stop_(stop) {}

    void read_boot() {
        const auto boot = record<512>(source_, volume_, volume_.offset);
        require(boot[510] == 0x55 && boot[511] == 0xaa, ErrorCode::invalid_format, "FAT boot sector signature missing");
        bytes_per_sector_ = le16(boot.data() + 11);
        sectors_per_cluster_ = boot[13];
        const auto reserved = le16(boot.data() + 14);
        const auto fats = boot[16];
        root_entries_ = le16(boot.data() + 17);
        const std::uint32_t total16 = le16(boot.data() + 19);
        const std::uint32_t fat16 = le16(boot.data() + 22);
        const auto total = total16 ? total16 : le32(boot.data() + 32);
        fat_sectors_ = fat16 ? fat16 : le32(boot.data() + 36);
        require((bytes_per_sector_ == 512 || bytes_per_sector_ == 1024 || bytes_per_sector_ == 2048
                    || bytes_per_sector_ == 4096)
                && sectors_per_cluster_ != 0 && (sectors_per_cluster_ & (sectors_per_cluster_ - 1)) == 0
                && reserved != 0 && fats != 0 && fats <= 4 && fat_sectors_ != 0 && total != 0,
            ErrorCode::invalid_format, "Invalid FAT boot parameters");
        const Offset root_sectors = (Offset{root_entries_} * 32 + bytes_per_sector_ - 1) / bytes_per_sector_;
        fat_start_ = Offset{reserved} * bytes_per_sector_;
        root_start_ = fat_start_ + Offset{fats} * fat_sectors_ * bytes_per_sector_;
        const auto data_sector = Offset{reserved} + Offset{fats} * fat_sectors_ + root_sectors;
        require(data_sector < total, ErrorCode::invalid_format, "FAT data area outside the volume");
        data_start_ = data_sector * bytes_per_sector_;
        clusters_ = (total - data_sector) / sectors_per_cluster_;
        cluster_size_ = Offset{bytes_per_sector_} * sectors_per_cluster_;
        bits_ = clusters_ < 4085 ? 12 : clusters_ < 65525 ? 16 : 32;
        if (bits_ == 32) {
            require(root_entries_ == 0, ErrorCode::invalid_format, "FAT32 volume with a fixed root directory");
            root_cluster_ = le32(boot.data() + 44);
        }
        // Keep the FAT inside the volume's addressable entries.
        clusters_ = std::min<std::uint64_t>(clusters_, Offset{fat_sectors_} * bytes_per_sector_ * 8 / bits_ - 2);
        out_.kind = bits_ == 12 ? "FAT12" : bits_ == 16 ? "FAT16" : "FAT32";
        out_.oem = trimmed(boot.data() + 3, 8);
        out_.label = trimmed(boot.data() + (bits_ == 32 ? 71 : 43), 11);
        if (out_.label == "NO NAME") out_.label.clear();
        out_.bytes_per_sector = bytes_per_sector_;
        out_.bytes_per_cluster = static_cast<std::uint32_t>(cluster_size_);
        out_.clusters = clusters_;
        out_.bytes = {volume_.offset, std::min(volume_.length, Offset{total} * bytes_per_sector_)};
    }

    void walk() {
        if (bits_ == 32) {
            directory(chain(root_cluster_, std::numeric_limits<Offset>::max(), nullptr), "", 0);
        } else {
            const auto length = Offset{root_entries_} * 32;
            bool truncated = false;
            const auto root = clip(volume_, volume_.offset + root_start_, length, truncated);
            directory({root}, "", 0);
        }
    }

private:
    std::uint32_t next(std::uint32_t cluster) {
        const Offset offset = bits_ == 12 ? cluster + cluster / 2 : Offset{cluster} * (bits_ / 8);
        const auto page = (fat_start_ + offset) / page_size;
        auto& bytes = page_bytes(page);
        const auto at = static_cast<std::size_t>((fat_start_ + offset) % page_size);
        const auto byte = [&](std::size_t i) -> std::uint32_t {
            if (at + i < bytes.size()) return bytes[at + i];
            auto& following = page_bytes(page + 1);
            return at + i - bytes.size() < following.size() ? following[at + i - bytes.size()] : 0;
        };
        if (bits_ == 12) {
            const auto value = byte(0) | (byte(1) << 8);
            return cluster & 1 ? value >> 4 : value & 0xfff;
        }
        if (bits_ == 16) return byte(0) | (byte(1) << 8);
        return (byte(0) | (byte(1) << 8) | (byte(2) << 16) | (byte(3) << 24)) & 0x0fffffffu;
    }

    Bytes& page_bytes(Offset page) {
        if (auto found = pages_.find(page); found != pages_.end()) return found->second;
        if (pages_.size() > 256) pages_.clear();
        const auto start = page * page_size;
        Bytes bytes;
        if (start < volume_.length) {
            bytes.resize(static_cast<std::size_t>(std::min<Offset>(page_size, volume_.length - start)));
            source_.read(volume_.offset + start, bytes);
        }
        return pages_.emplace(page, std::move(bytes)).first->second;
    }

    [[nodiscard]] bool valid(std::uint32_t cluster) const { return cluster >= 2 && cluster < clusters_ + 2; }

    [[nodiscard]] bool end_of_chain(std::uint32_t value) const {
        return bits_ == 12 ? value >= 0xff8 : bits_ == 16 ? value >= 0xfff8 : value >= 0x0ffffff8;
    }

    void append(std::vector<Range>& extents, std::uint32_t cluster, Offset& remaining, bool& clipped) {
        const auto offset = data_start_ + Offset{cluster - 2} * cluster_size_;
        bool truncated = false;
        const auto range = clip(volume_, volume_.offset + offset, std::min(remaining, cluster_size_), truncated);
        clipped = clipped || truncated;
        remaining -= std::min(remaining, cluster_size_);
        if (range.length == 0) return;
        if (!extents.empty() && extents.back().offset + extents.back().length == range.offset) {
            extents.back().length += range.length;
        } else {
            extents.push_back(range);
        }
    }

    // Follows a cluster chain for up to `size` bytes.
    std::vector<Range> chain(std::uint32_t first, Offset size, bool* complete) {
        std::vector<Range> extents;
        bool ok = true;
        bool clipped = false;
        std::set<std::uint32_t> seen;
        auto cluster = first;
        auto remaining = size;
        for (std::size_t steps = 0; remaining != 0; ++steps) {
            if (steps % 1024 == 0) check_stop(stop_);
            if (!valid(cluster) || steps >= limits_.max_chain || !seen.insert(cluster).second) {
                ok = size == std::numeric_limits<Offset>::max() && end_of_chain(cluster);
                break;
            }
            append(extents, cluster, remaining, clipped);
            const auto following = next(cluster);
            if (end_of_chain(following)) {
                ok = size == std::numeric_limits<Offset>::max() || remaining == 0;
                break;
            }
            cluster = following;
        }
        if (complete) *complete = ok && !clipped;
        return extents;
    }

    // Classic undelete: the clusters of a deleted file are assumed contiguous.
    std::vector<Range> contiguous(std::uint32_t first, Offset size) {
        std::vector<Range> extents;
        bool clipped = false;
        auto remaining = size;
        for (auto cluster = first; remaining != 0 && valid(cluster); ++cluster) append(extents, cluster, remaining, clipped);
        return extents;
    }

    void directory(const std::vector<Range>& data, const std::string& parent, std::size_t depth) {
        if (depth > limits_.max_depth) {
            out_.complete = false;
            return;
        }
        std::vector<std::pair<std::uint8_t, std::string>> long_name;
        std::uint8_t long_checksum{};
        for (const auto& extent : data) {
            for (Offset at = 0; at + 32 <= extent.length; at += 32) {
                check_stop(stop_);
                std::array<std::uint8_t, 32> e{};
                source_.read(extent.offset + at, e);
                if (e[0] == 0) return;
                const auto attributes = e[11];
                if (attributes == 0x0f) {
                    // Long file name fragment, stored last part first.
                    std::array<std::uint8_t, 26> units{};
                    std::copy_n(e.begin() + 1, 10, units.begin());
                    std::copy_n(e.begin() + 14, 12, units.begin() + 10);
                    std::copy_n(e.begin() + 28, 4, units.begin() + 22);
                    if ((e[0] & 0x40) && e[0] != 0xe5) long_name.clear();
                    long_name.emplace_back(e[0], utf16_text(units.data(), 13));
                    long_checksum = e[13];
                    continue;
                }
                const bool deleted = e[0] == 0xe5;
                if (attributes & 0x08) {
                    if (depth == 0 && !deleted && out_.label.empty()) out_.label = trimmed(e.data(), 11);
                    long_name.clear();
                    continue;
                }
                auto base = trimmed(e.data(), 8);
                const auto extension = trimmed(e.data() + 8, 3);
                if (base == "." || base == "..") {
                    long_name.clear();
                    continue;
                }
                std::uint8_t checksum = 0;
                for (std::size_t i = 0; i < 11; ++i) checksum = static_cast<std::uint8_t>(((checksum & 1) << 7) + (checksum >> 1) + e[i]);
                if (!base.empty() && e[0] == 0x05) base[0] = static_cast<char>(0xe5);
                if (deleted && !base.empty()) base[0] = '_';
                if (e[12] & 0x08) for (auto& c : base) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                auto ext = extension;
                if (e[12] & 0x10) for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                std::string name = ext.empty() ? base : base + "." + ext;
                if (!long_name.empty() && (deleted || long_checksum == checksum)) {
                    std::string full;
                    for (auto it = long_name.rbegin(); it != long_name.rend(); ++it) full += it->second;
                    if (!full.empty()) name = full;
                }
                long_name.clear();

                if (out_.entries.size() >= limits_.max_entries) {
                    out_.complete = false;
                    return;
                }
                FatEntry entry;
                entry.name = name;
                entry.path = parent + "/" + name;
                entry.directory = (attributes & 0x10) != 0;
                entry.deleted = deleted;
                entry.attributes = attributes;
                entry.size = le32(e.data() + 28);
                entry.first_cluster = (bits_ == 32 ? std::uint32_t{le16(e.data() + 20)} << 16 : 0) | le16(e.data() + 26);
                entry.created_dos = (std::uint32_t{le16(e.data() + 16)} << 16) | le16(e.data() + 14);
                entry.modified_dos = (std::uint32_t{le16(e.data() + 24)} << 16) | le16(e.data() + 22);
                if (entry.directory) {
                    if (!deleted && valid(entry.first_cluster) && visited_.insert(entry.first_cluster).second) {
                        bool complete = true;
                        auto children = chain(entry.first_cluster, std::numeric_limits<Offset>::max(), &complete);
                        entry.extents = children;
                        entry.chain_complete = complete;
                        out_.entries.push_back(entry);
                        directory(children, entry.path, depth + 1);
                        continue;
                    }
                } else if (entry.size != 0 && valid(entry.first_cluster)) {
                    if (deleted) {
                        entry.extents = contiguous(entry.first_cluster, entry.size);
                        entry.chain_complete = false;
                    } else {
                        entry.extents = chain(entry.first_cluster, entry.size, &entry.chain_complete);
                    }
                }
                out_.entries.push_back(std::move(entry));
            }
        }
    }

    static constexpr Offset page_size = 64 * 1024;
    const ByteSource& source_;
    Range volume_;
    FatVolume& out_;
    const FatLimits& limits_;
    std::stop_token stop_;
    std::uint32_t bytes_per_sector_{};
    std::uint32_t sectors_per_cluster_{};
    std::uint32_t root_entries_{};
    std::uint32_t fat_sectors_{};
    std::uint32_t root_cluster_{};
    Offset fat_start_{};
    Offset root_start_{};
    Offset data_start_{};
    Offset cluster_size_{};
    std::uint64_t clusters_{};
    unsigned bits_{};
    std::unordered_map<Offset, Bytes> pages_;
    std::set<std::uint32_t> visited_;
};

} // namespace

FatVolume inspect_fat(const ByteSource& source, Range volume, FatLimits limits, std::stop_token stop) {
    check_range(source, volume);
    check_stop(stop);
    FatVolume out;
    Fat fat(source, volume, out, limits, stop);
    fat.read_boot();
    fat.walk();
    return out;
}

} // namespace cybinarylab
