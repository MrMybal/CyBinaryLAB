#include <cybinarylab/assessment.hpp>
#include <cybinarylab/hashes.hpp>
#include <cybinarylab/rules.hpp>
#include <cybinarylab/volumes.hpp>

#include <algorithm>
#include <cstring>
#include <iostream>
#include <random>
#include <string>

namespace {

using namespace cybinarylab;
using namespace std::string_view_literals;

void check(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

template<class Call>
void expect(ErrorCode code, Call call, std::string_view message) {
    try {
        call();
    } catch (const Error& error) {
        if (error.code() == code) return;
        throw;
    }
    throw std::runtime_error("Expected an error: " + std::string(message));
}

Bytes bytes(std::string_view text) { return {text.begin(), text.end()}; }

void put16(Bytes& b, std::size_t at, std::uint16_t v) {
    b[at] = static_cast<std::uint8_t>(v);
    b[at + 1] = static_cast<std::uint8_t>(v >> 8);
}

void put32(Bytes& b, std::size_t at, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) b[at + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(v >> (8 * i));
}

void put64(Bytes& b, std::size_t at, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) b[at + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(v >> (8 * i));
}

std::uint32_t crc32(const std::uint8_t* data, std::size_t size) {
    std::uint32_t crc = 0xffffffffu;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
    }
    return crc ^ 0xffffffffu;
}

void test_digests() {
    const auto abc = bytes("abc");
    const auto d = digests(MemorySource(abc), {0, 3});
    check(d.md5 == "900150983cd24fb0d6963f7d28e17f72", "MD5 of abc");
    check(d.sha1 == "a9993e364706816aba3e25717850c26c9cd0d89d", "SHA-1 of abc");
    check(d.sha256 == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256 of abc");
    const auto empty = digests(MemorySource(abc), {0, 0});
    check(empty.md5 == "d41d8cd98f00b204e9800998ecf8427e" && empty.sha1 == "da39a3ee5e6b4b0d3255bfef95601890afd80709",
        "Digests of nothing");
    const Bytes million(1'000'000, 'a');
    const auto big = digests(MemorySource(million), {0, million.size()});
    check(big.md5 == "7707d6ae4e027c70eea2a935c2296f21", "MD5 across blocks");
    check(big.sha1 == "34aa973cd4c4daa4f61eeb2bdbad27316534016f", "SHA-1 across blocks");
}

// A 64-sector FAT12 volume: 1 reserved sector, two one-sector FATs, a 16-entry root.
Bytes fat12_volume() {
    Bytes v(64 * 512);
    const Bytes boot_jump{0xeb, 0x3c, 0x90};
    std::ranges::copy(boot_jump, v.begin());
    std::memcpy(v.data() + 3, "MSDOS5.0", 8);
    put16(v, 11, 512);
    v[13] = 1;
    put16(v, 14, 1);
    v[16] = 2;
    put16(v, 17, 16);
    put16(v, 19, 64);
    v[21] = 0xf8;
    put16(v, 22, 1);
    std::memcpy(v.data() + 43, "TESTVOL    ", 11);
    std::memcpy(v.data() + 54, "FAT12   ", 8);
    v[510] = 0x55;
    v[511] = 0xaa;
    const auto fat = [&](std::uint32_t cluster, std::uint32_t value) {
        for (std::size_t copy = 0; copy < 2; ++copy) {
            auto* table = v.data() + 512 * (1 + copy);
            const auto at = cluster * 3 / 2;
            if (cluster % 2 == 0) {
                table[at] = static_cast<std::uint8_t>(value);
                table[at + 1] = static_cast<std::uint8_t>((table[at + 1] & 0xf0) | ((value >> 8) & 0x0f));
            } else {
                table[at] = static_cast<std::uint8_t>((table[at] & 0x0f) | ((value << 4) & 0xf0));
                table[at + 1] = static_cast<std::uint8_t>(value >> 4);
            }
        }
    };
    fat(0, 0xff8);
    fat(1, 0xfff);
    fat(2, 3);
    fat(3, 0xfff);
    fat(4, 0xfff);
    fat(5, 0xfff);
    const auto entry = [&](std::size_t at, const char* short_name, std::uint8_t attributes, std::uint16_t cluster,
                           std::uint32_t size) {
        std::memcpy(v.data() + at, short_name, 11);
        v[at + 11] = attributes;
        put16(v, at + 26, cluster);
        put32(v, at + 28, size);
    };
    const std::size_t root = 3 * 512;
    // Long name "Hello world.txt" for HELLOW~1.TXT.
    const char short_name[] = "HELLOW~1TXT";
    std::uint8_t checksum = 0;
    for (int i = 0; i < 11; ++i) checksum = static_cast<std::uint8_t>(((checksum & 1) << 7) + (checksum >> 1) + short_name[i]);
    const std::u16string long_name = u"Hello world.txt";
    const auto lfn = [&](std::size_t at, std::uint8_t order, std::size_t first) {
        v[at] = order;
        v[at + 11] = 0x0f;
        v[at + 13] = checksum;
        const std::size_t slots[]{1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
        for (std::size_t i = 0; i < 13; ++i) {
            const auto index = first + i;
            const std::uint16_t unit = index < long_name.size() ? long_name[index] : index == long_name.size() ? 0 : 0xffff;
            put16(v, at + slots[i], unit);
        }
    };
    lfn(root, 0x42, 13);
    lfn(root + 32, 0x01, 0);
    entry(root + 64, short_name, 0x20, 2, 600);
    entry(root + 96, "DOCS       ", 0x10, 4, 0);
    entry(root + 128, "\xe5" "ELETED TXT", 0x20, 6, 5);
    // Data: cluster N starts at sector 4 + (N - 2).
    const auto cluster = [](std::uint32_t n) { return std::size_t{4 + n - 2} * 512; };
    std::fill_n(v.begin() + static_cast<std::ptrdiff_t>(cluster(2)), 600, std::uint8_t{'h'});
    entry(cluster(4), ".          ", 0x10, 4, 0);
    entry(cluster(4) + 32, "..         ", 0x10, 0, 0);
    entry(cluster(4) + 64, "A       BIN", 0x20, 5, 10);
    std::memcpy(v.data() + cluster(5), "0123456789", 10);
    std::memcpy(v.data() + cluster(6), "gone!", 5);
    return v;
}

void test_fat() {
    const auto image = fat12_volume();
    const MemorySource source(image);
    const auto volume = inspect_fat(source, source.extent());
    check(volume.kind == "FAT12" && volume.label == "TESTVOL" && volume.bytes_per_cluster == 512, "FAT12 boot sector");
    const auto find = [&](std::string_view path) -> const FatEntry& {
        const auto it = std::ranges::find(volume.entries, path, &FatEntry::path);
        check(it != volume.entries.end(), "Missing FAT entry");
        return *it;
    };
    const auto& hello = find("/Hello world.txt");
    check(!hello.directory && hello.size == 600 && hello.chain_complete, "Long file name and size");
    check(hello.extents.size() == 1 && hello.extents[0] == Range{4 * 512, 600}, "Contiguous cluster chain becomes one extent");
    check(find("/DOCS").directory, "Subdirectory");
    const auto& nested = find("/DOCS/A.BIN");
    check(nested.extents.size() == 1 && nested.extents[0] == Range{7 * 512, 10}, "File in a subdirectory");
    const auto& deleted = find("/_ELETED.TXT");
    check(deleted.deleted && deleted.extents.size() == 1 && deleted.extents[0] == Range{8 * 512, 5},
        "Deleted file keeps a best-effort extent");
    check(volume.complete && volume.entries.size() == 4, "Exact FAT entry list");
    check(!inspect_partitions(source, source.extent()), "A FAT boot sector is not a partition table");

    // The same volume behind an MBR partition starting at LBA 1.
    Bytes disk(512 + image.size());
    std::ranges::copy(image, disk.begin() + 512);
    disk[446] = 0x80;
    disk[446 + 4] = 0x01;
    put32(disk, 446 + 8, 1);
    put32(disk, 446 + 12, 64);
    disk[510] = 0x55;
    disk[511] = 0xaa;
    const MemorySource whole(disk);
    const auto table = inspect_partitions(whole, whole.extent());
    check(table && table->scheme == PartitionScheme::mbr && table->partitions.size() == 1, "MBR partition");
    const auto& partition = table->partitions.front();
    check(partition.bytes == Range{512, 64 * 512} && partition.bootable && !partition.truncated
        && partition.description == "FAT12", "MBR partition range and type");
    check(inspect_fat(whole, partition.bytes).entries.size() == 4, "FAT inside a partition");
}

void test_gpt() {
    Bytes disk(40 * 512);
    disk[446 + 4] = 0xee;
    put32(disk, 446 + 8, 1);
    put32(disk, 446 + 12, 39);
    disk[510] = 0x55;
    disk[511] = 0xaa;
    auto* header = disk.data() + 512;
    std::memcpy(header, "EFI PART", 8);
    put32(disk, 512 + 8, 0x00010000);
    put32(disk, 512 + 12, 92);
    put64(disk, 512 + 72, 2);
    put32(disk, 512 + 80, 4);
    put32(disk, 512 + 84, 128);
    const std::uint8_t basic_data[]{0xa2, 0xa0, 0xd0, 0xeb, 0xe5, 0xb9, 0x33, 0x44, 0x87, 0xc0, 0x68, 0xb6, 0xb7, 0x26, 0x99, 0xc7};
    auto* entry = disk.data() + 2 * 512;
    std::memcpy(entry, basic_data, 16);
    put64(disk, 2 * 512 + 32, 34);
    put64(disk, 2 * 512 + 40, 39);
    const std::u16string name = u"Data";
    for (std::size_t i = 0; i < name.size(); ++i) put16(disk, 2 * 512 + 56 + 2 * i, name[i]);
    put32(disk, 512 + 88, crc32(entry, 4 * 128));
    put32(disk, 512 + 16, crc32(header, 92));
    const MemorySource source(disk);
    const auto table = inspect_partitions(source, source.extent());
    check(table && table->scheme == PartitionScheme::gpt && table->partitions.size() == 1, "GPT partition");
    const auto& partition = table->partitions.front();
    check(partition.name == "Data" && partition.description == "Microsoft basic data"
        && partition.bytes == Range{34 * 512, 6 * 512}, "GPT entry fields");
    disk[2 * 512 + 40] ^= 1;
    const MemorySource corrupt(disk);
    expect(ErrorCode::integrity, [&] { (void)inspect_partitions(corrupt, corrupt.extent()); }, "GPT CRC");
}

void test_rules() {
    const auto data = bytes("MZ..hello HELLO h\0e\0l\0l\0o\0 xhellox AB12CD..AB9999CD"sv);
    const MemorySource source(data);
    const RuleSet rules(R"(
        // Comments are fine.
        private rule base { condition: uint16(0) == 0x5A4D }
        rule words : demo test {
            meta: author = "lab" score = 5
            strings:
                $plain = "hello"
                $any = "hello" nocase
                $wide = "hello" wide
                $word = "hello" fullword
            condition: base and #plain == 2 and #any == 3 and $wide and #word == 1 and $plain at 4
        }
        rule bytes {
            strings: $h = { 41 42 ?? 3? [0-4] 43 44 }
            condition: #h == 2 and $h in (20..filesize) and 1 of them
        }
        rule set { strings: $a1 = "AB" $a2 = "CD" $b = "nothere" condition: all of ($a*) and not $b }
        rule never { strings: $x = "absent" condition: $x or filesize > 1MB }
    )");
    check(rules.size() == 5, "Rule count");
    const auto result = rules.scan(source, source.extent());
    std::vector<std::string> names;
    for (const auto& match : result.matches) names.push_back(match.rule);
    check(names == std::vector<std::string>{"words", "bytes", "set"}, "Matching rules, private ones hidden");
    const auto& words = result.matches.front();
    check(words.tags == std::vector<std::string>{"demo", "test"} && words.meta.size() == 2, "Tags and meta");
    const auto wide = std::ranges::find(words.strings, std::string("$wide"), &RuleStringMatch::identifier);
    check(wide != words.strings.end() && wide->bytes.length == 10, "Wide string range");

    const RuleSet global(R"(global rule gate { condition: filesize < 10 } rule any_rule { condition: true })");
    check(global.scan(source, source.extent()).matches.empty(), "A false global rule hides the others");

    for (const auto* invalid : {R"(import "pe" rule a { condition: true })",
             R"(rule a { strings: $r = /abc/ condition: $r })",
             R"(rule a { strings: $h = { 41 ( 42 | 43 ) } condition: $h })",
             R"(rule a { strings: $h = { 41 [2-] 42 } condition: $h })",
             R"(rule a { condition: $missing })",
             R"(rule a { condition: for any i in (1..2) : (true) })",
             R"(rule a { condition: true } rule a { condition: true })"}) {
        expect(ErrorCode::invalid_format, [&] { (void)RuleSet(invalid); }, invalid);
    }
}

void test_assessment() {
    Bytes data(8192);
    std::mt19937 random(7);
    for (auto& byte : data) byte = static_cast<std::uint8_t>(random());
    const MemorySource source(data);
    ExecutableInfo info{ExecutableFormat::pe, source.extent(), false, {}};
    ExecutableImage image{};
    image.bytes = source.extent();
    image.architecture = "AMD64";
    image.entry_point = 0x500000;
    image.sections.push_back({"UPX1", {}, Range{0, 4096}, Range{0x401000, 4096}, 0xe0000020, true});
    image.sections.push_back({".data", {}, Range{4096, 4096}, Range{0x402000, 4096}, 0xc0000040, false});
    for (const char* name : {"VirtualAllocEx", "WriteProcessMemory", "CreateRemoteThread", "LoadLibraryA", "GetProcAddress"}) {
        image.imports.push_back({name, "KERNEL32.dll", {}, {}, {}, false});
    }
    info.images.push_back(image);
    const auto findings = assess_executable(source, info);
    const auto has = [&](std::string_view code) {
        return std::ranges::any_of(findings, [&](const Finding& finding) { return finding.code == code; });
    };
    check(has("wx-section") && has("packer-name") && has("packed-section") && has("entry-outside-code")
        && has("few-imports") && has("imports-injection") && has("imports-dynamic"), "Executable indicators");
    check(std::ranges::is_sorted(findings, std::greater{}, [](const Finding& f) { return f.score.value_or(0); }),
        "Findings are ranked");
}

} // namespace

int main() {
    try {
        test_digests();
        test_fat();
        test_gpt();
        test_rules();
        test_assessment();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
