#include <cybinarylab/formats.hpp>

#include "detail.hpp"

#include <miniz.h>

#include <ostream>
#include <ranges>

namespace cybinarylab {
namespace {

using namespace detail;
using namespace std::string_view_literals;

constexpr auto zip_local = "PK\x03\x04"sv;
constexpr auto zip_end = "PK\x05\x06"sv;
constexpr auto zip_central = "PK\x01\x02"sv;
constexpr auto zip_descriptor = "PK\x07\x08"sv;
constexpr auto zip64_end = "PK\x06\x06"sv;
constexpr auto zip64_locator = "PK\x06\x07"sv;
constexpr auto zip_digital_signature = "PK\x05\x05"sv;
constexpr auto max16 = std::numeric_limits<std::uint16_t>::max();
constexpr auto max32 = std::numeric_limits<std::uint32_t>::max();

// Bytes the backward ZIP64 record search may still read across every candidate of one
// inspect_zip call. Without a shared budget, crafted inputs with many end-record candidates
// repeat a search of up to max_validation_bytes per candidate.
thread_local Offset* extended_search_budget = nullptr;

class ExtendedSearchBudget {
public:
    explicit ExtendedSearchBudget(Offset bytes) : remaining_(bytes), previous_(extended_search_budget) {
        if (!previous_) extended_search_budget = &remaining_;
    }
    ~ExtendedSearchBudget() {
        if (!previous_) extended_search_budget = nullptr;
    }
    ExtendedSearchBudget(const ExtendedSearchBudget&) = delete;
    ExtendedSearchBudget& operator=(const ExtendedSearchBudget&) = delete;

private:
    Offset remaining_;
    Offset* previous_;
};

struct Directory {
    Offset start{};
    Offset size{};
    Offset archive_start{};
    Offset entries{};
    bool zip64{};
};

template<class Visitor>
void reverse_end_records(const ByteSource& source, Range starts, std::string_view magic, Visitor visitor,
    std::stop_token stop) {
    std::array<std::uint8_t, block_size + 3> buffer{};
    while (starts.length != 0) {
        check_stop(stop);
        const auto count = static_cast<std::size_t>(std::min<Offset>(block_size, starts.length));
        starts.length -= count;
        const auto offset = starts.offset + starts.length;
        auto bytes = std::span(buffer).first(count + 3);
        source.read(offset, bytes);
        for (std::size_t i = count; i != 0; --i) {
            if (is(bytes.data() + i - 1, magic) && visitor(offset + i - 1)) return;
        }
    }
}

Directory zip_directory(const ByteSource& source, Range available, Offset eocd,
    std::span<const std::uint8_t, 22> end, ParseLimits limits, std::stop_token stop) {
    const auto entries = le16(end.data() + 10);
    const auto disk_entries = le16(end.data() + 8);
    const auto size = le32(end.data() + 12);
    const auto offset = le32(end.data() + 16);
    const auto disk = le16(end.data() + 4);
    const auto directory_disk = le16(end.data() + 6);
    require((disk == 0 || disk == max16) && (directory_disk == 0 || directory_disk == max16),
        ErrorCode::unsupported, "Multi-volume ZIP is unsupported");
    const bool needs_zip64 = disk == max16 || directory_disk == max16 || entries == max16
        || disk_entries == max16 || size == max32 || offset == max32;

    if (eocd - available.offset >= 20) {
        const auto locator_offset = eocd - 20;
        const auto locator = record<20>(source, available, locator_offset);
        if (is(locator.data(), zip64_locator)) {
            const auto relative = le64(locator.data() + 8);
            std::optional<Directory> found;
            bool inconsistent_record = false;
            auto test = [&](Offset position) {
                if (position < available.offset || position > locator_offset || locator_offset - position < 56
                    || relative > position - available.offset) return false;
                const auto fields = record<56>(source, available, position);
                if (!is(fields.data(), zip64_end) || le64(fields.data() + 4) != locator_offset - position - 12) {
                    return false;
                }
                const auto length = le64(fields.data() + 40);
                const auto directory_offset = le64(fields.data() + 48);
                const auto entries64 = le64(fields.data() + 32);
                if (length > relative || directory_offset != relative - length) return false;
                require(le32(locator.data() + 4) == 0 && le32(locator.data() + 16) == 1
                    && le32(fields.data() + 16) == 0 && le32(fields.data() + 20) == 0
                    && le64(fields.data() + 24) == entries64, ErrorCode::unsupported,
                    "Multi-volume ZIP64 is unsupported");
                if ((entries != max16 && entries != entries64) || (disk_entries != max16 && disk_entries != entries64)
                    || (size != max32 && size != length) || (offset != max32 && offset != directory_offset)) {
                    inconsistent_record = true;
                    return false;
                }
                found = Directory{position - length, length, position - relative, entries64, true};
                return true;
            };
            const auto available_prefix = locator_offset - available.offset;
            if (available_prefix >= 56) {
                const auto nearest = locator_offset - 56;
                if (!test(nearest) && relative < available_prefix - 56) {
                    const auto root_guess = available.offset + relative;
                    if (!test(root_guess)) {
                        auto amount = std::min(nearest - root_guess, limits.max_validation_bytes);
                        if (extended_search_budget) {
                            amount = std::min(amount, *extended_search_budget);
                            *extended_search_budget -= amount;
                        }
                        reverse_end_records(source, {nearest - amount, amount}, zip64_end, test, stop);
                        if (!found && !inconsistent_record && amount < nearest - root_guess && needs_zip64) {
                            throw Error(ErrorCode::limit_exceeded, "ZIP64 extensible record search limit exceeded");
                        }
                    }
                }
            }
            if (found) return *found;
            require(!inconsistent_record, ErrorCode::invalid_format, "ZIP64 and legacy directory fields disagree");
        }
    }
    require(!needs_zip64, ErrorCode::invalid_format, "ZIP64 directory record or locator missing");
    require(disk_entries == entries, ErrorCode::unsupported, "Multi-volume ZIP is unsupported");
    require(eocd - available.offset >= Offset{size} + offset,
        ErrorCode::invalid_format, "ZIP directory points outside source");
    return {eocd - size, size, eocd - size - offset, entries, false};
}

struct ZipFields {
    Offset plain{};
    Offset packed{};
    Offset local{};
    std::uint32_t disk{};
    bool wide_sizes{};
    bool zip64{};
};

ZipFields expand_extra(const ByteSource& source, Range extra_range, ZipFields fields, bool central) {
    const bool plain64 = fields.plain == max32;
    const bool packed64 = fields.packed == max32;
    const bool local64 = central && fields.local == max32;
    const bool disk64 = central && fields.disk == max16;
    fields.wide_sizes = plain64 || packed64;
    fields.zip64 = fields.wide_sizes || local64 || disk64;
    if (!fields.zip64) return fields;
    auto extra = read_bytes(source, extra_range, max16);
    std::size_t position = 0;
    while (extra.size() - position >= 4) {
        const auto id = le16(extra.data() + position);
        const auto length = le16(extra.data() + position + 2);
        position += 4;
        require(length <= extra.size() - position, ErrorCode::invalid_format, "Truncated ZIP extra field");
        if (id != 1) {
            position += length;
            continue;
        }
        const auto end = position + length;
        auto read64 = [&] {
            require(end - position >= 8, ErrorCode::invalid_format, "Incomplete ZIP64 extra field");
            const auto value = le64(extra.data() + position);
            position += 8;
            return value;
        };
        if (!central) {
            // Local ZIP64 extras contain both sizes, including streaming placeholders.
            const auto plain = read64();
            const auto packed = read64();
            if (plain64) fields.plain = plain;
            if (packed64) fields.packed = packed;
            return fields;
        }
        if (plain64) fields.plain = read64();
        if (packed64) fields.packed = read64();
        if (local64) fields.local = read64();
        if (disk64) {
            require(end - position >= 4, ErrorCode::invalid_format, "Incomplete ZIP64 disk field");
            fields.disk = le32(extra.data() + position);
        }
        return fields;
    }
    throw Error(ErrorCode::invalid_format, "ZIP64 extra field missing");
}

void check_record_limit(std::size_t count, ParseLimits limits) {
    require(count < limits.max_records, ErrorCode::limit_exceeded, "ZIP record count limit exceeded");
}

Offset descriptor_size(const ByteSource& source, Range area, Offset position, const ZipEntry& entry, bool wide) {
    const Offset body_size = wide ? 20 : 12;
    check_record(area, {position, body_size});
    std::array<std::uint8_t, 24> descriptor{};
    const auto length = area.contains({position, body_size + 4}) ? body_size + 4 : body_size;
    source.read(position, std::span(descriptor).first(static_cast<std::size_t>(length)));
    const auto matches = [&](const std::uint8_t* fields) {
        return le32(fields) == entry.crc32
            && (wide ? le64(fields + 4) : le32(fields + 4)) == entry.compressed.length
            && (wide ? le64(fields + 12) : le32(fields + 8)) == entry.uncompressed_size;
    };
    if (length == body_size + 4 && is(descriptor.data(), zip_descriptor) && matches(descriptor.data() + 4)) {
        return body_size + 4;
    }
    require(matches(descriptor.data()), ErrorCode::invalid_format, "Inconsistent ZIP data descriptor");
    return body_size;
}

OfficePackageHint office_package_hint(const std::vector<ZipEntry>& entries) {
    const auto has = [&](std::string_view name) {
        return std::ranges::any_of(entries, [&](const ZipEntry& entry) { return entry.name == name; });
    };
    if (has("[Content_Types].xml") && has("_rels/.rels")) {
        if (has("word/document.xml")) return OfficePackageHint::word;
        if (has("xl/workbook.xml")) return OfficePackageHint::spreadsheet;
        if (has("ppt/presentation.xml")) return OfficePackageHint::presentation;
    }
    return OfficePackageHint::none;
}

template<class Emit>
void stream_zip_entry(const ByteSource& source, const ZipEntry& entry, Offset max_bytes,
    std::stop_token stop, Emit emit) {
    check_stop(stop);
    check_range(source, entry.compressed);
    require((entry.flags & 0x2041u) == 0, ErrorCode::unsupported, "Encrypted ZIP members are unsupported");
    require(entry.method == 0 || entry.method == 8, ErrorCode::unsupported, "Unsupported ZIP compression method");
    require(entry.uncompressed_size <= max_bytes && entry.compressed.length <= max_bytes,
        ErrorCode::limit_exceeded, "ZIP member exceeds extraction limit");
    std::uint32_t crc = 0xffffffffu;
    Offset written = 0;
    auto output = [&](std::span<const std::uint8_t> bytes) {
        require(bytes.size() <= entry.uncompressed_size - written,
            ErrorCode::integrity, "ZIP stream exceeds the declared member size");
        crc = update_crc(crc, bytes);
        written += bytes.size();
        if (!bytes.empty()) emit(bytes);
    };
    if (entry.method == 0) {
        require(entry.compressed.length == entry.uncompressed_size, ErrorCode::integrity,
            "Stored ZIP member sizes differ");
        visit_blocks(source, entry.compressed, stop, output);
    } else {
        require(entry.compressed.length > 0, ErrorCode::invalid_format, "Empty DEFLATE stream");
        std::array<std::uint8_t, block_size> input{};
        std::array<std::uint8_t, TINFL_LZ_DICT_SIZE> dictionary{};
        tinfl_decompressor decoder{};
        tinfl_init(&decoder);
        Offset loaded = 0;
        std::size_t input_size = 0;
        std::size_t input_position = 0;
        std::size_t output_position = 0;
        for (;;) {
            check_stop(stop);
            if (input_position == input_size && loaded < entry.compressed.length) {
                input_size = static_cast<std::size_t>(
                    std::min<Offset>(input.size(), entry.compressed.length - loaded));
                input_position = 0;
                source.read(entry.compressed.offset + loaded, std::span(input).first(input_size));
                loaded += input_size;
            }
            auto consumed = input_size - input_position;
            auto produced = dictionary.size() - output_position;
            const auto flags = static_cast<mz_uint32>(loaded < entry.compressed.length ? TINFL_FLAG_HAS_MORE_INPUT : 0);
            const auto status = tinfl_decompress(&decoder, input.data() + input_position, &consumed,
                dictionary.data(), dictionary.data() + output_position, &produced, flags);
            require(status >= TINFL_STATUS_DONE, ErrorCode::invalid_format, "Invalid ZIP DEFLATE stream");
            input_position += consumed;
            output(std::span(dictionary).subspan(output_position, produced));
            output_position = (output_position + produced) % dictionary.size();
            if (status == TINFL_STATUS_DONE) {
                require(loaded == entry.compressed.length && input_position == input_size,
                    ErrorCode::invalid_format, "Extra data after ZIP DEFLATE stream");
                break;
            }
            require(consumed != 0 || produced != 0
                || (status == TINFL_STATUS_NEEDS_MORE_INPUT && loaded < entry.compressed.length
                    && input_position == input_size),
                ErrorCode::invalid_format, "ZIP DEFLATE stream made no progress");
        }
    }
    check_stop(stop);
    require(written == entry.uncompressed_size && (crc ^ 0xffffffffu) == entry.crc32,
        ErrorCode::integrity, "ZIP member size or CRC mismatch");
}

} // namespace

ZipInfo inspect_zip_at_end_record(const ByteSource& source, Range available, Offset end_record,
    ParseLimits limits, std::stop_token stop) {
    check_range(source, available);
    check_stop(stop);
    const auto end = record<22>(source, available, end_record);
    require(is(end.data(), zip_end), ErrorCode::invalid_format, "ZIP end record signature missing");
    const auto comment_size = le16(end.data() + 20);
    check_record(available, {end_record, end.size() + comment_size});
    const auto directory = zip_directory(source, available, end_record, end, limits, stop);
    require(directory.entries <= limits.max_records && directory.size <= limits.max_validation_bytes,
        ErrorCode::limit_exceeded, "ZIP directory validation limit exceeded");
    const auto archive_start = directory.archive_start;
    const auto archive_end = end_record + end.size() + comment_size;
    ZipInfo result{{archive_start, archive_end - archive_start}, {directory.start, directory.size},
        {}, {}, directory.zip64, {end_record, end.size() + comment_size}};
    const Range local_area{archive_start, directory.start - archive_start};
    const auto directory_end = directory.start + directory.size;
    auto position = directory.start;

    for (Offset index = 0; index < directory.entries; ++index) {
        check_stop(stop);
        const auto fields = record<46>(source, result.central_directory, position);
        require(is(fields.data(), zip_central), ErrorCode::invalid_format, "Invalid ZIP central record");
        const auto name_size = le16(fields.data() + 28);
        const auto extra_size = le16(fields.data() + 30);
        const auto entry_comment = le16(fields.data() + 32);
        const Offset record_size = fields.size() + name_size + extra_size + entry_comment;
        check_record(result.central_directory, {position, record_size});
        const auto expanded = expand_extra(source, {position + fields.size() + name_size, extra_size},
            {le32(fields.data() + 24), le32(fields.data() + 20), le32(fields.data() + 42),
                le16(fields.data() + 34)}, true);
        require(expanded.disk == 0, ErrorCode::unsupported, "Multi-volume ZIP member is unsupported");
        require(name_size != 0 && expanded.local < local_area.length,
            ErrorCode::invalid_format, "Invalid ZIP member name or offset");
        const auto name = read_bytes(source, {position + fields.size(), name_size}, name_size);
        const Range central_record{position, record_size};
        position += record_size;
        const auto local_position = archive_start + expanded.local;
        const auto local = record<30>(source, local_area, local_position);
        const auto flags = le16(fields.data() + 8);
        const auto method = le16(fields.data() + 10);
        require(is(local.data(), zip_local) && le16(local.data() + 6) == flags
            && le16(local.data() + 8) == method && le16(local.data() + 26) == name_size,
            ErrorCode::invalid_format, "ZIP local record disagrees with central directory");
        const auto local_extra_size = le16(local.data() + 28);
        const Offset local_header_size = local.size() + name_size + local_extra_size;
        check_record(local_area, {local_position, local_header_size});
        const Range data{local_position + local_header_size, expanded.packed};
        check_record(local_area, data);
        const auto local_name = read_bytes(source, {local_position + local.size(), name_size}, name_size);
        require(name == local_name, ErrorCode::invalid_format, "ZIP member names disagree");
        const auto local_fields = expand_extra(source,
            {local_position + local.size() + name_size, local_extra_size},
            {le32(local.data() + 22), le32(local.data() + 18), 0, 0}, false);
        ZipEntry entry{string_bytes(name.data(), name.size()),
            {local_position, local_header_size + data.length}, data, expanded.plain,
            le32(fields.data() + 16), method, flags, expanded.zip64 || local_fields.zip64, central_record};
        if ((flags & 8u) != 0) {
            entry.local_record.length += descriptor_size(source, local_area,
                data.offset + data.length, entry, expanded.wide_sizes || local_fields.wide_sizes);
        } else {
            require(le32(local.data() + 14) == entry.crc32 && local_fields.packed == expanded.packed
                && local_fields.plain == expanded.plain, ErrorCode::invalid_format,
                "ZIP sizes or CRC disagree");
        }
        result.zip64 |= entry.zip64;
        result.entries.push_back(std::move(entry));
    }
    if (position < directory_end) {
        const auto signature = record<6>(source, result.central_directory, position);
        require(is(signature.data(), zip_digital_signature)
            && signature.size() + le16(signature.data() + 4) == directory_end - position,
            ErrorCode::invalid_format, "Unexpected data after ZIP directory entries");
        position = directory_end;
    }
    require(position == directory_end && (directory.entries != 0 || local_area.length == 0),
        ErrorCode::invalid_format, "ZIP directory does not end at the end record");
    std::vector<Range> local_records;
    local_records.reserve(result.entries.size());
    for (const auto& entry : result.entries) local_records.push_back(entry.local_record);
    std::ranges::sort(local_records, {}, &Range::offset);
    auto previous_end = archive_start;
    for (const auto& local : local_records) {
        require(local.offset >= previous_end, ErrorCode::invalid_format, "Overlapping ZIP members");
        previous_end = local.offset + local.length;
    }
    require(local_records.empty() || local_records.front().offset == archive_start,
        ErrorCode::unsupported, "ZIP with bytes preceding its first member is unsupported");
    result.office_hint = office_package_hint(result.entries);
    return result;
}

ZipInfo inspect_zip(const ByteSource& source, Range available, ParseLimits limits, std::stop_token stop) {
    check_range(source, available);
    check_stop(stop);
    const auto start = record<4>(source, available, available.offset);
    if (is(start.data(), zip_end)) {
        return inspect_zip_at_end_record(source, available, available.offset, limits, stop);
    }
    require(is(start.data(), zip_local) || is(start.data(), zip64_end),
        ErrorCode::invalid_format, "ZIP local signature missing");
    const auto search_size = std::min(available.length, limits.max_validation_bytes);
    const ExtendedSearchBudget budget(limits.max_validation_bytes);
    std::array<std::uint8_t, block_size + 3> buffer{};
    std::size_t candidates = 0;
    std::optional<Error> rejected;
    std::optional<ZipInfo> result;
    const auto try_end = [&](Offset offset) {
        check_record_limit(candidates, limits);
        ++candidates;
        try {
            auto zip = inspect_zip_at_end_record(source, available, offset, limits, stop);
            if (zip.bytes.offset == available.offset) {
                result = std::move(zip);
                return true;
            }
        } catch (const Error& error) {
            if (error.code() == ErrorCode::io || error.code() == ErrorCode::cancelled) throw;
            if (!rejected || error.code() == ErrorCode::unsupported || error.code() == ErrorCode::limit_exceeded) {
                rejected = error;
            }
        }
        return false;
    };
    // The terminal window is independent of archive size, including sparse ZIP64 inputs.
    const auto tail_size = std::min<Offset>(available.length, 22ull + max16);
    const auto tail_start = available.offset + (available.length - tail_size);
    if (tail_size >= 22) {
        reverse_end_records(source, {tail_start, tail_size - 21}, zip_end, try_end, stop);
        if (result) return std::move(*result);
    }
    const auto prefix_size = std::min(search_size, tail_start - available.offset);
    for (Offset scanned = 0; scanned < prefix_size;) {
        check_stop(stop);
        const auto count = static_cast<std::size_t>(std::min<Offset>(block_size, prefix_size - scanned));
        const auto lookahead = static_cast<std::size_t>(std::min<Offset>(3, available.length - scanned - count));
        const auto bytes = std::span(buffer).first(count + lookahead);
        source.read(available.offset + scanned, bytes);
        for (std::size_t i = 0; i < count && i + zip_end.size() <= bytes.size(); ++i) {
            if (!is(bytes.data() + i, zip_end)) continue;
            if (try_end(available.offset + scanned + i)) return std::move(*result);
        }
        scanned += count;
    }
    require(search_size >= tail_start - available.offset, ErrorCode::limit_exceeded, "ZIP end search limit exceeded");
    if (rejected) throw *rejected;
    throw Error(ErrorCode::truncated, "Matching ZIP end record was not found");
}

Bytes read_zip_entry(const ByteSource& source, const ZipEntry& entry, Offset max_bytes, std::stop_token stop) {
    Bytes bytes;
    (void)sized(entry.uncompressed_size, std::min<Offset>(bytes.max_size(), max_bytes));
    stream_zip_entry(source, entry, max_bytes, stop, [&](auto block) {
        bytes.insert(bytes.end(), block.begin(), block.end());
    });
    return bytes;
}

void copy_zip_entry(const ByteSource& source, const ZipEntry& entry, std::ostream& destination,
    Offset max_bytes, std::stop_token stop) {
    require(static_cast<bool>(destination), ErrorCode::io, "ZIP output stream is not writable");
    stream_zip_entry(source, entry, max_bytes, stop, [&](auto block) {
        destination.write(reinterpret_cast<const char*>(block.data()), static_cast<std::streamsize>(block.size()));
        require(static_cast<bool>(destination), ErrorCode::io, "Cannot write ZIP member");
    });
}

void verify_zip_entry(const ByteSource& source, const ZipEntry& entry, Offset max_bytes, std::stop_token stop) {
    stream_zip_entry(source, entry, max_bytes, stop, [](auto) {});
}

} // namespace cybinarylab
