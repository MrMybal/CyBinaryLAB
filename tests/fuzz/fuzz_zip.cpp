// ZIP / ZIP64: inspect_zip, inspect_zip_at_end_record, read_zip_entry, verify_zip_entry.

#include "fuzz_common.hpp"

#include <algorithm>
#include <array>
#include <string_view>
#include <vector>

namespace {

using namespace cybinarylab;
using namespace std::string_view_literals;

constexpr std::size_t max_entries_checked = 8;
constexpr std::size_t max_end_records_tried = 8;

bool at(std::span<const std::uint8_t> bytes, std::size_t offset, std::string_view magic) {
    return bytes.size() - offset >= magic.size()
        && std::equal(magic.begin(), magic.end(), bytes.begin() + static_cast<std::ptrdiff_t>(offset),
            [](char a, std::uint8_t b) { return static_cast<std::uint8_t>(a) == b; });
}

void check_archive(const ByteSource& source, const ZipInfo& zip) {
    fuzz::expect_inside(source, zip.bytes, "ZipInfo::bytes outside source");
    fuzz::expect(zip.bytes.contains(zip.central_directory), "central directory outside archive");
    fuzz::expect(zip.bytes.contains(zip.end_record), "end record outside archive");
    std::size_t checked = 0;
    for (const auto& entry : zip.entries) {
        fuzz::expect(zip.bytes.contains(entry.local_record), "ZIP local record outside archive");
        fuzz::expect(entry.local_record.contains(entry.compressed), "ZIP member data outside its local record");
        fuzz::expect(zip.central_directory.contains(entry.central_record), "ZIP central record outside directory");
        if (checked++ == max_entries_checked) continue;
        fuzz::guard([&] { verify_zip_entry(source, entry, fuzz::max_member_bytes); });
        fuzz::guard([&] {
            const auto plain = read_zip_entry(source, entry, fuzz::max_member_bytes);
            fuzz::expect(plain.size() == entry.uncompressed_size, "read_zip_entry size differs from the entry");
        });
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const auto bytes = fuzz::input(data, size);
    const MemorySource source(bytes);
    const auto limits = fuzz::parse_limits();

    // Archive starting at the first byte (local header, ZIP64 end record or empty archive).
    fuzz::guard([&] { check_archive(source, inspect_zip(source, source.extent(), limits)); });

    // Archive starting at the first local signature after a prefix.
    for (std::size_t i = 1; i + 4 <= bytes.size() && i < 4096; ++i) {
        if (at(bytes, i, "PK\x03\x04"sv)) {
            fuzz::guard([&] {
                check_archive(source, inspect_zip(source, {i, size - i}, limits));
            });
            break;
        }
    }

    // Explicit end records, last first, as the carving scanner reports them.
    std::size_t tried = 0;
    for (std::size_t i = bytes.size() >= 4 ? bytes.size() - 4 + 1 : 0; i-- > 0 && tried < max_end_records_tried;) {
        if (!at(bytes, i, "PK\x05\x06"sv)) continue;
        ++tried;
        fuzz::guard([&] {
            check_archive(source, inspect_zip_at_end_record(source, source.extent(), i, limits));
        });
    }
    return 0;
}
