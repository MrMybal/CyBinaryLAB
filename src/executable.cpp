#include <cybinarylab/executable.hpp>

#include "detail.hpp"

#ifdef CYBINARYLAB_HAS_LIEF
#include <LIEF/ELF.hpp>
#include <LIEF/MachO.hpp>
#include <LIEF/PE.hpp>
#include <LIEF/config.h>

#include <unordered_map>
#include <unordered_set>

#if !LIEF_PE_SUPPORT || !LIEF_ELF_SUPPORT || !LIEF_MACHO_SUPPORT
#error "CyBinaryLab requires a LIEF SDK with PE, ELF and Mach-O enabled"
#endif
#endif

namespace cybinarylab {
namespace {

using namespace detail;

std::vector<Offset> convert_address(const ExecutableImage& image, Offset value, bool from_file) {
    std::vector<Offset> results;
    for (const auto& mapping : image.mappings) {
        const auto start = from_file ? mapping.file_bytes.offset : mapping.virtual_address;
        const auto target = from_file ? mapping.virtual_address : mapping.file_bytes.offset;
        if (value < start) continue;
        const auto relative = value - start;
        if (relative < mapping.file_bytes.length && relative <= std::numeric_limits<Offset>::max() - target) {
            results.push_back(target + relative);
        }
    }
    std::ranges::sort(results);
    results.erase(std::unique(results.begin(), results.end()), results.end());
    return results;
}

#ifdef CYBINARYLAB_HAS_LIEF
class RecordBudget {
public:
    RecordBudget(std::size_t limit, std::stop_token stop) : remaining_(limit), stop_(stop) {}

    template<class T>
    void add(std::vector<T>& destination, T item) {
        check_stop(stop_);
        require(remaining_ != 0, ErrorCode::limit_exceeded, "Executable record count exceeded");
        --remaining_;
        destination.push_back(std::move(item));
    }

private:
    std::size_t remaining_;
    std::stop_token stop_;
};

Offset address_sum(Offset address, Offset relative) {
    require(relative <= std::numeric_limits<Offset>::max() - address,
        ErrorCode::invalid_format, "Executable address overflow");
    return address + relative;
}

std::optional<Range> file_range(Range image, Offset offset, Offset length) {
    if (length == 0) return std::nullopt;
    require(Range{0, image.length}.contains({offset, length}), ErrorCode::truncated,
        "Executable record exceeds its image");
    return Range{image.offset + offset, length};
}

std::optional<Range> virtual_range(Offset address, Offset length) {
    if (length == 0) return std::nullopt;
    (void)address_sum(address, length - 1);
    return Range{address, length};
}

// Section headers are not used by loaders, so hostile files often corrupt them. A section that
// points past the image or overflows the address space keeps its name and flags, with the
// unusable range dropped or clipped, instead of failing the whole inspection.
std::optional<Range> section_file_range(Range image, Offset offset, Offset length) {
    if (length == 0 || offset >= image.length) return std::nullopt;
    return Range{image.offset + offset, std::min(length, image.length - offset)};
}

std::optional<Range> section_virtual_range(Offset address, Offset relative, Offset length) {
    if (length == 0 || relative > std::numeric_limits<Offset>::max() - address) return std::nullopt;
    const auto start = address + relative;
    if (length - 1 > std::numeric_limits<Offset>::max() - start) return std::nullopt;
    return Range{start, length};
}

void add_mapping(ExecutableImage& image, std::optional<Range> file, std::optional<Range> memory,
    RecordBudget& budget) {
    if (file && memory) {
        file->length = std::min(file->length, memory->length);
        budget.add(image.mappings, ExecutableMapping{*file, memory->offset});
    }
}

void add_library(ExecutableImage& image, const std::string& name, RecordBudget& budget) {
    if (!name.empty() && std::ranges::find(image.libraries, name) == image.libraries.end()) {
        budget.add(image.libraries, name);
    }
}

Bytes stage_image(const ByteSource& source, Range range, std::stop_token stop) {
    Bytes bytes(sized(range.length, Bytes{}.max_size()));
    for (std::size_t position = 0; position < bytes.size();) {
        check_stop(stop);
        const auto count = std::min(block_size, bytes.size() - position);
        source.read(range.offset + position, std::span(bytes).subspan(position, count));
        position += count;
    }
    return bytes;
}

ExecutableImage inspect_pe_image(Bytes contents, Range range, RecordBudget& budget, std::stop_token stop) {
    LIEF::PE::ParserConfig config;
    config.parse_signature = false;
    config.parse_rsrc = false;
    config.parse_reloc = false;
    auto pe = LIEF::PE::Parser::parse(std::move(contents), config);
    check_stop(stop);
    require(pe != nullptr, ErrorCode::invalid_format, "LIEF could not parse the PE image");
    ExecutableImage image{};
    image.bytes = range;
    image.architecture = LIEF::PE::to_string(pe->header().machine());
    image.architecture_code = static_cast<std::uint32_t>(pe->header().machine());
    image.bits = pe->type() == LIEF::PE::PE_TYPE::PE32_PLUS ? 64 : 32;
    const auto& header = pe->optional_header();
    const auto base = header.imagebase();
    image.image_base = base;
    if (header.addressof_entrypoint() != 0) image.entry_point = address_sum(base, header.addressof_entrypoint());
    add_mapping(image, section_file_range(range, 0, header.sizeof_headers()),
        section_virtual_range(base, 0, header.sizeof_headers()), budget);
    for (const auto& section : pe->sections()) {
        const auto file = section_file_range(range, section.pointerto_raw_data(), section.sizeof_raw_data());
        const auto size = section.virtual_size() != 0 ? section.virtual_size() : section.sizeof_raw_data();
        const auto memory = section_virtual_range(base, section.virtual_address(), size);
        const auto executable = section.has_characteristic(LIEF::PE::Section::CHARACTERISTICS::MEM_EXECUTE);
        budget.add(image.sections, {section.name(), {}, file, memory, section.characteristics(), executable});
        add_mapping(image, file, memory, budget);
    }
    for (const auto& library : pe->imports()) {
        add_library(image, library.name(), budget);
        for (const auto& entry : library.entries()) {
            ExecutableImport result{entry.name(), library.name(), {}, {}, {}, false};
            if (entry.is_ordinal()) {
                result.name.clear();
                result.ordinal = entry.ordinal();
            }
            if (entry.iat_address() != 0) result.slot_address = address_sum(base, entry.iat_address());
            budget.add(image.imports, std::move(result));
        }
    }
    for (const auto& library : pe->delay_imports()) {
        add_library(image, library.name(), budget);
        Offset entry_rva = library.iat();
        for (const auto& entry : library.entries()) {
            ExecutableImport result{entry.name(), library.name(), {}, {}, {}, true};
            if (entry.is_ordinal()) {
                result.name.clear();
                result.ordinal = entry.ordinal();
            }
            if (entry_rva != 0) {
                result.slot_address = address_sum(base, entry_rva);
                entry_rva = address_sum(entry_rva, image.bits / 8);
            }
            budget.add(image.imports, std::move(result));
        }
    }
    for (const auto& symbol : pe->symbols()) {
        if (symbol.name().empty()) continue;
        const auto section_index = symbol.section_idx();
        ExecutableSymbol result{symbol.name(), SymbolTable::static_table, symbol.value(),
            {}, {}, {}, section_index > 0 || symbol.is_absolute(), {}};
        if (section_index > 0 && static_cast<std::size_t>(section_index) <= image.sections.size()) {
            const auto& section = image.sections[static_cast<std::size_t>(section_index - 1)];
            if (section.virtual_range) result.virtual_address = address_sum(section.virtual_range->offset, symbol.value());
        }
        budget.add(image.symbols, std::move(result));
    }
    if (const auto* exports = pe->get_export()) {
        for (const auto& entry : exports->entries()) {
            ExecutableSymbol result{entry.name(), SymbolTable::export_table, entry.function_rva(),
                {}, {}, entry.ordinal(), !entry.is_extern() && !entry.is_forwarded() && entry.address() != 0, {}};
            if (result.defined) result.virtual_address = address_sum(base, entry.address());
            if (entry.is_forwarded()) result.forward_target = entry.forward_information().key();
            budget.add(image.symbols, std::move(result));
        }
    }
    return image;
}

ExecutableImage inspect_elf_image(const Bytes& contents, Range range, RecordBudget& budget, std::stop_token stop) {
    LIEF::ELF::ParserConfig config;
    config.parse_relocations = false;
    config.parse_notes = false;
    config.parse_overlay = false;
    auto elf = LIEF::ELF::Parser::parse(contents, config);
    check_stop(stop);
    require(elf != nullptr, ErrorCode::invalid_format, "LIEF could not parse the ELF image");
    ExecutableImage image{};
    image.bytes = range;
    const auto& header = elf->header();
    image.architecture = LIEF::ELF::to_string(header.machine_type());
    image.architecture_code = static_cast<std::uint32_t>(header.machine_type());
    image.bits = header.identity_class() == LIEF::ELF::Header::CLASS::ELF64 ? 64 : 32;
    image.architecture_flags = header.processor_flag();
    constexpr std::uint32_t arm_be8 = 0x00800000;
    // AArch64 and Arm BE8 encode instructions little-endian even in big-endian ELF files.
    const bool little_code = header.machine_type() == LIEF::ELF::ARCH::AARCH64
        || (header.machine_type() == LIEF::ELF::ARCH::ARM && (image.architecture_flags & arm_be8) != 0);
    if (!little_code && header.identity_data() == LIEF::ELF::Header::ELF_DATA::MSB) {
        image.instruction_byte_order = ByteOrder::big_endian;
    }
    image.relocatable = header.file_type() == LIEF::ELF::Header::FILE_TYPE::REL;
    if (!image.relocatable && header.entrypoint() != 0) image.entry_point = header.entrypoint();
    for (const auto& region : elf->segments()) {
        if (image.relocatable || region.type() != LIEF::ELF::Segment::TYPE::LOAD) continue;
        const auto file = file_range(range, region.file_offset(), region.physical_size());
        const auto memory = virtual_range(region.virtual_address(), region.virtual_size());
        require(region.physical_size() <= region.virtual_size(), ErrorCode::invalid_format,
            "ELF load segment is larger on disk than in memory");
        add_mapping(image, file, memory, budget);
    }
    if (!image.mappings.empty()) image.image_base = elf->imagebase();
    for (const auto& section : elf->sections()) {
        if (section.type() == LIEF::ELF::Section::TYPE::SHT_NULL_) continue;
        const auto file = section.type() == LIEF::ELF::Section::TYPE::NOBITS
            ? std::nullopt : section_file_range(range, section.offset(), section.size());
        const auto memory = !image.relocatable && section.has(LIEF::ELF::Section::FLAGS::ALLOC)
            ? section_virtual_range(section.virtual_address(), 0, section.size()) : std::nullopt;
        budget.add(image.sections, {section.name(), {}, file, memory, section.flags(),
            section.has(LIEF::ELF::Section::FLAGS::EXECINSTR)});
    }
    for (const auto& library : elf->imported_libraries()) add_library(image, library, budget);

    struct VersionRequirement {
        std::string_view library;
        std::string_view version;
    };
    std::unordered_map<std::uint16_t, VersionRequirement> versions;
    for (const auto& requirement : elf->symbols_version_requirement()) {
        check_stop(stop);
        for (const auto& entry : requirement.auxiliary_symbols()) {
            const auto index = static_cast<std::uint16_t>(entry.other() & 0x7fffu);
            if (index > 1) versions.try_emplace(index, VersionRequirement{requirement.name(), entry.name()});
        }
    }
    const auto add_symbol = [&](const LIEF::ELF::Symbol& symbol, SymbolTable table) {
        if (symbol.name().empty()) return;
        const auto index = symbol.shndx();
        ExecutableSymbol result{symbol.name(), table, symbol.value(), {}, symbol.size(), {}, index != 0, {}};
        if (index > 0 && index < 0xff00u && !image.relocatable && symbol.type() != LIEF::ELF::Symbol::TYPE::TLS) {
            result.virtual_address = symbol.value();
        }
        budget.add(image.symbols, std::move(result));
        if (table != SymbolTable::dynamic_table || index != 0 || symbol.is_local()) return;
        ExecutableImport import{symbol.name(), {}, {}, {}, {}, false};
        if (const auto* version = symbol.symbol_version()) {
            const auto found = versions.find(static_cast<std::uint16_t>(version->value() & 0x7fffu));
            if (found != versions.end()) {
                import.library = found->second.library;
                import.version = found->second.version;
            }
        }
        budget.add(image.imports, std::move(import));
    };
    for (const auto& symbol : elf->symtab_symbols()) add_symbol(symbol, SymbolTable::static_table);
    for (const auto& symbol : elf->dynamic_symbols()) add_symbol(symbol, SymbolTable::dynamic_table);
    return image;
}

using MachFormat = LIEF::MachO::Header::FILE_TYPE;
using MachSection = LIEF::MachO::Section;

bool macho_zero_fill(MachSection::TYPE type) {
    return type == MachSection::TYPE::ZEROFILL || type == MachSection::TYPE::GB_ZEROFILL
        || type == MachSection::TYPE::THREAD_LOCAL_ZEROFILL;
}

void add_macho_mapping(ExecutableImage& image, const LIEF::MachO::SegmentCommand& segment, RecordBudget& budget) {
    const auto file = file_range(image.bytes, segment.file_offset(), segment.file_size());
    const auto memory = virtual_range(segment.virtual_address(), segment.virtual_size());
    if (!file || !memory) return;
    const auto mapped_length = std::min(file->length, memory->length);
    std::vector<Range> holes;
    for (const auto& section : segment.sections()) {
        if (macho_zero_fill(section.type())) {
            if (const auto hole = section_virtual_range(section.virtual_address(), 0, section.size())) holes.push_back(*hole);
        }
    }
    std::ranges::sort(holes, {}, &Range::offset);
    Offset position = 0;
    const auto add_part = [&](Offset until) {
        if (until > position) {
            budget.add(image.mappings, ExecutableMapping{{file->offset + position, until - position},
                memory->offset + position});
        }
    };
    // The segment's file length may include page padding over a zero-fill section.
    // Those padding bytes are not the section's backing data.
    for (const auto hole : holes) {
        const auto start = std::max(hole.offset, memory->offset);
        const auto relative = start - memory->offset;
        if (relative >= mapped_length) break;
        const auto skip = start - hole.offset;
        if (skip >= hole.length) continue;
        add_part(relative);
        position = std::max(position, relative + std::min(hole.length - skip, mapped_length - relative));
    }
    add_part(mapped_length);
}

ExecutableImage inspect_macho_image(const Bytes& contents, Range range, RecordBudget& budget, std::stop_token stop) {
    auto config = LIEF::MachO::ParserConfig::deep();
    config.parse_dyld_rebases = false;
    config.parse_overlay = false;
    auto parsed = LIEF::MachO::Parser::parse(contents, config);
    check_stop(stop);
    require(parsed && parsed->size() == 1 && parsed->at(0), ErrorCode::invalid_format,
        "LIEF could not parse the thin Mach-O image");
    const auto& macho = *parsed->at(0);
    ExecutableImage image{};
    image.bytes = range;
    const auto& header = macho.header();
    image.architecture = LIEF::MachO::to_string(header.cpu_type());
    image.architecture_code = static_cast<std::uint32_t>(header.cpu_type());
    image.architecture_subtype = header.cpu_subtype();
    image.bits = header.is_64bit() ? 64 : 32;
    const auto magic = be32(contents.data());
    if (magic == 0xfeedfaceu || magic == 0xfeedfacfu) image.instruction_byte_order = ByteOrder::big_endian;
    image.relocatable = header.file_type() == MachFormat::OBJECT;
    if (!image.relocatable) {
        image.image_base = macho.imagebase();
        if (macho.has_entrypoint()) image.entry_point = macho.entrypoint();
        for (const auto& segment : macho.segments()) {
            check_stop(stop);
            add_macho_mapping(image, segment, budget);
        }
    }
    for (const auto& section : macho.sections()) {
        const auto file = macho_zero_fill(section.type()) ? std::nullopt
            : section_file_range(range, section.offset(), section.size());
        const auto memory = image.relocatable ? std::nullopt
            : section_virtual_range(section.virtual_address(), 0, section.size());
        const bool executable = section.has(MachSection::FLAGS::PURE_INSTRUCTIONS)
            || section.has(MachSection::FLAGS::SOME_INSTRUCTIONS);
        budget.add(image.sections, {section.name(), section.segment_name(), file, memory, section.raw_flags(), executable});
    }
    std::vector<std::string_view> dependencies;
    for (const auto& library : macho.libraries()) {
        if (library.command() == LIEF::MachO::LoadCommand::TYPE::ID_DYLIB) continue;
        add_library(image, library.name(), budget);
        dependencies.push_back(library.name());
    }
    using Symbol = LIEF::MachO::Symbol;
    using Export = LIEF::MachO::ExportInfo;
    for (const auto& symbol : macho.symbols()) {
        if (symbol.name().empty()) continue;
        if (symbol.origin() != Symbol::ORIGIN::DYLD_EXPORT) {
            const auto table = symbol.origin() == Symbol::ORIGIN::DYLD_BIND
                ? SymbolTable::dynamic_table : SymbolTable::static_table;
            ExecutableSymbol result{symbol.name(), table, symbol.value(), {}, {}, {},
                symbol.type() != Symbol::TYPE::UNDEFINED && symbol.type() != Symbol::TYPE::PREBOUND, {}};
            if (!image.relocatable && (symbol.raw_type() & 0xe0) == 0 && symbol.type() == Symbol::TYPE::SECTION) {
                result.virtual_address = symbol.value();
            }
            budget.add(image.symbols, std::move(result));
        }
        if (const auto* entry = symbol.export_info()) {
            const bool reexport = entry->has(Export::FLAGS::REEXPORT);
            ExecutableSymbol result{symbol.name(), SymbolTable::export_table, entry->address(), {}, {}, {}, !reexport, {}};
            if (!reexport && image.image_base && entry->kind() == Export::KIND::REGULAR) {
                result.virtual_address = address_sum(*image.image_base, entry->address());
            }
            if (reexport) {
                if (const auto* library = entry->alias_library()) result.forward_target = library->name() + ":";
                if (const auto* alias = entry->alias()) result.forward_target += alias->name();
            }
            budget.add(image.symbols, std::move(result));
        }
    }

    std::unordered_set<std::string_view> with_binding;
    for (const auto& binding : macho.bindings()) {
        const auto* symbol = binding.symbol();
        if (!symbol || symbol->name().empty()) continue;
        const auto* library = binding.library();
        budget.add(image.imports, {symbol->name(), library ? library->name() : std::string{}, {},
            {}, binding.address(), false});
        with_binding.insert(symbol->name());
    }
    if (!image.relocatable) {
        for (const auto& symbol : macho.imported_symbols()) {
            if (symbol.name().empty() || with_binding.contains(symbol.name()) || symbol.value() != 0) continue;
            std::string library_name;
            if (const auto* library = symbol.library()) {
                library_name = library->name();
            } else {
                const auto ordinal = static_cast<std::size_t>(symbol.library_ordinal());
                if (ordinal > 0 && ordinal <= dependencies.size() && Symbol::is_valid_index_ordinal(symbol.library_ordinal())) {
                    library_name = dependencies[ordinal - 1];
                }
            }
            budget.add(image.imports, {symbol.name(), std::move(library_name), {}, {}, {}, false});
        }
    }
    return image;
}

bool thin_macho(std::uint32_t magic) {
    return magic == 0xfeedfaceu || magic == 0xcefaedfeu || magic == 0xfeedfacfu || magic == 0xcffaedfeu;
}

struct UniversalSlice {
    Range bytes;
    std::uint32_t architecture{};
};

std::vector<UniversalSlice> universal_slices(const ByteSource& source, Range range, std::uint32_t magic,
    ExecutableLimits limits, std::stop_token stop) {
    const bool wide = magic == 0xcafebabfu || magic == 0xbfbafecau;
    const bool big = magic == 0xcafebabeu || magic == 0xcafebabfu;
    const auto read32 = big ? be32 : le32;
    const auto read64 = [&](const std::uint8_t* data) -> Offset {
        return big ? (Offset{be32(data)} << 32) | be32(data + 4) : le64(data);
    };
    const auto header = record<8>(source, range, range.offset);
    const auto count = read32(header.data() + 4);
    require(count > 0, ErrorCode::invalid_format, "Universal Mach-O has no architecture");
    require(count <= limits.max_images, ErrorCode::limit_exceeded, "Universal Mach-O image count exceeded");
    const auto width = wide ? 32u : 20u;
    const Offset table_size = header.size() + Offset{count} * width;
    check_record(range, {range.offset, table_size});
    std::vector<UniversalSlice> result;
    for (std::uint32_t i = 0; i < count; ++i) {
        check_stop(stop);
        std::array<std::uint8_t, 32> entry{};
        source.read(range.offset + header.size() + Offset{i} * width, std::span(entry).first(width));
        const auto offset = wide ? read64(entry.data() + 8) : read32(entry.data() + 8);
        const auto length = wide ? read64(entry.data() + 16) : read32(entry.data() + 12);
        require(offset >= table_size && length >= 4, ErrorCode::invalid_format, "Invalid universal Mach-O slice");
        result.push_back({*file_range(range, offset, length), read32(entry.data())});
    }
    auto by_offset = result;
    std::ranges::sort(by_offset, {}, [](const UniversalSlice& slice) { return slice.bytes.offset; });
    for (std::size_t i = 1; i < by_offset.size(); ++i) {
        const auto previous = by_offset[i - 1].bytes;
        require(previous.length <= by_offset[i].bytes.offset - previous.offset,
            ErrorCode::invalid_format, "Overlapping universal Mach-O slices");
    }
    return result;
}
#endif

} // namespace

bool lief_available() noexcept {
#ifdef CYBINARYLAB_HAS_LIEF
    return true;
#else
    return false;
#endif
}

ExecutableInfo inspect_executable(const ByteSource& source, Range range, ExecutableLimits limits, std::stop_token stop) {
#ifdef CYBINARYLAB_HAS_LIEF
    check_range(source, range);
    check_stop(stop);
    require(range.length <= limits.max_input_bytes, ErrorCode::limit_exceeded, "Executable input size exceeded");
    require(limits.max_images > 0, ErrorCode::limit_exceeded, "Executable image count exceeded");
    RecordBudget budget(limits.max_records, stop);
    const auto signature = record<4>(source, range, range.offset);
    ExecutableInfo result{ExecutableFormat::pe, range, false, {}};
    if (is(signature.data(), "MZ")) {
        result.images.push_back(inspect_pe_image(stage_image(source, range, stop), range, budget, stop));
    } else if (is(signature.data(), "\x7f" "ELF")) {
        result.format = ExecutableFormat::elf;
        result.images.push_back(inspect_elf_image(stage_image(source, range, stop), range, budget, stop));
    } else {
        const auto magic = be32(signature.data());
        result.format = ExecutableFormat::macho;
        result.universal = magic == 0xcafebabeu || magic == 0xbebafecau || magic == 0xcafebabfu || magic == 0xbfbafecau;
        if (result.universal) {
            for (const auto& slice : universal_slices(source, range, magic, limits, stop)) {
                const auto bytes = stage_image(source, slice.bytes, stop);
                require(thin_macho(be32(bytes.data())), ErrorCode::invalid_format,
                    "Universal Mach-O slice is not a thin Mach-O");
                auto image = inspect_macho_image(bytes, slice.bytes, budget, stop);
                require(image.architecture_code == slice.architecture, ErrorCode::invalid_format,
                    "Universal Mach-O architecture disagrees with its slice");
                result.images.push_back(std::move(image));
            }
        } else {
            require(thin_macho(magic), ErrorCode::unsupported, "Expected a PE, ELF or Mach-O image");
            result.images.push_back(inspect_macho_image(stage_image(source, range, stop), range, budget, stop));
        }
    }
    return result;
#else
    (void)source;
    (void)range;
    (void)limits;
    check_stop(stop);
    throw Error(ErrorCode::unsupported, "Executable inspection requires CYBINARYLAB_WITH_LIEF");
#endif
}

std::vector<Offset> file_offset_to_va(const ExecutableImage& image, Offset offset) {
    return convert_address(image, offset, true);
}

std::vector<Offset> va_to_file_offset(const ExecutableImage& image, Offset address) {
    return convert_address(image, address, false);
}

} // namespace cybinarylab
