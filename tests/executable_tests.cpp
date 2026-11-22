#include <cybinarylab/disassembly.hpp>

#include <algorithm>
#include <array>
#include <iostream>

namespace {

using namespace cybinarylab;

void check(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

template<class Call>
void expect(ErrorCode code, Call call) {
    try {
        call();
    } catch (const Error& error) {
        if (error.code() == code) return;
        throw;
    }
    throw std::runtime_error("Expected CyBinaryLab error");
}

const ExecutableImage& one_image(const ExecutableInfo& file, ExecutableFormat format) {
    check(file.format == format && !file.universal && file.images.size() == 1, "Expected one executable image");
    return file.images.front();
}

const ExecutableSection& section(const ExecutableImage& image, std::string_view name) {
    const auto found = std::ranges::find(image.sections, name, &ExecutableSection::name);
    check(found != image.sections.end(), "Executable section missing");
    return *found;
}

void check_round_trip(const ExecutableImage& image, const ExecutableSection& target) {
    check(target.file_bytes && target.virtual_range, "Section has no file/virtual ranges");
    const auto offset = target.file_bytes->offset;
    const auto address = target.virtual_range->offset;
    const auto addresses = file_offset_to_va(image, offset);
    const auto offsets = va_to_file_offset(image, address);
    check(std::ranges::find(addresses, address) != addresses.end()
        && std::ranges::find(offsets, offset) != offsets.end(), "File ↔ virtual address round trip");
}

void test_mapping_helper() {
    ExecutableImage image{};
    image.mappings = {{{32, 8}, 0x2000}, {{32, 8}, 0x1000}, {{32, 8}, 0x2000}, {{64, 8}, 0x1000}};
    check(file_offset_to_va(image, 33) == std::vector<Offset>{0x1001, 0x2001}, "Preserve distinct aliases");
    check(va_to_file_offset(image, 0x1001) == std::vector<Offset>{33, 65}, "Preserve ambiguous file offsets");
    check(file_offset_to_va(image, 40).empty() && va_to_file_offset(image, 0x1008).empty(), "Half-open mappings");
}

void test_pe(const std::filesystem::path& fixtures) {
    const FileSource source(fixtures / "sample-pe.bin");
    const auto info = inspect_executable(source, source.extent());
    const auto& image = one_image(info, ExecutableFormat::pe);
    check(image.bits == 64 && image.architecture_code == 0x8664 && image.image_base == 0x180000000ull,
        "PE architecture and preferred image base");
    check(!image.entry_point && file_offset_to_va(image, 0) == std::vector<Offset>{*image.image_base},
        "PE DLL without entry point and mapped headers");
    const auto& text = section(image, ".text");
    check_round_trip(image, text);
    check(text.file_bytes->length > text.virtual_range->length
        && file_offset_to_va(image, text.file_bytes->offset + text.virtual_range->length).empty(),
        "PE raw alignment padding has no section VA");
    const auto& data = section(image, ".data");
    check(data.file_bytes && data.virtual_range && data.virtual_range->length > data.file_bytes->length
        && va_to_file_offset(image, data.virtual_range->offset + data.file_bytes->length).empty(),
        "PE zero-filled section tail has no file offset");
    const auto named = std::ranges::find(image.imports, "supplied", &ExecutableImport::name);
    check(named != image.imports.end() && named->library == "cyexample.dll" && named->slot_address
        && !va_to_file_offset(image, *named->slot_address).empty() && !named->ordinal, "PE named import and IAT");
    const auto ordinal = std::ranges::find_if(image.imports, [](const auto& import) { return import.ordinal == 7; });
    check(ordinal != image.imports.end() && ordinal->name.empty() && ordinal->library == "cyexample.dll",
        "PE ordinal import");
    const auto delayed = std::ranges::find(image.imports, "delayed", &ExecutableImport::name);
    check(delayed != image.imports.end() && delayed->delayed && delayed->library == "cyexample-delay.dll"
        && delayed->slot_address && !va_to_file_offset(image, *delayed->slot_address).empty(), "PE delay import and IAT");
    const auto exported = std::ranges::find_if(image.symbols, [](const auto& symbol) {
        return symbol.name == "cy_entry" && symbol.table == SymbolTable::export_table;
    });
    check(exported != image.symbols.end() && exported->defined && exported->virtual_address
        && text.virtual_range->contains({*exported->virtual_address, 1}), "PE export symbol in .text");
    check(std::ranges::any_of(image.symbols, [&](const auto& symbol) {
        return symbol.name == "cy_entry" && symbol.table == SymbolTable::static_table
            && symbol.virtual_address == exported->virtual_address;
    }), "PE COFF symbol and export share a virtual address");
    expect(ErrorCode::limit_exceeded, [&] { (void)inspect_executable(source, source.extent(), {.max_input_bytes = 8}); });
    expect(ErrorCode::limit_exceeded, [&] { (void)inspect_executable(source, source.extent(), {.max_records = 1}); });
    std::stop_source cancel;
    cancel.request_stop();
    expect(ErrorCode::cancelled, [&] { (void)inspect_executable(source, source.extent(), {}, cancel.get_token()); });
}

void test_elf(const std::filesystem::path& fixtures) {
    const FileSource source(fixtures / "sample-elf.bin");
    const auto info = inspect_executable(source, source.extent());
    const auto& image = one_image(info, ExecutableFormat::elf);
    check(image.bits == 64 && image.architecture_code == 62 && !image.relocatable, "ELF header");
    check(image.libraries == std::vector<std::string>{"libcyexample.so"}, "ELF DT_NEEDED");
    const auto imported = std::ranges::find(image.imports, "supplied_data", &ExecutableImport::name);
    check(imported != image.imports.end() && imported->version == "CYEXAMPLE_1"
        && imported->library == "libcyexample.so", "ELF versioned data import and provider");
    check(std::ranges::any_of(image.symbols, [](const auto& symbol) {
        return symbol.name == "cy_entry" && symbol.table == SymbolTable::dynamic_table
            && symbol.virtual_address.has_value();
    }), "ELF dynamic symbol with a virtual address");
    check(std::ranges::any_of(image.symbols, [](const auto& symbol) {
        return symbol.name == "cy_entry" && symbol.table == SymbolTable::static_table;
    }), "ELF static symbol table");
    check_round_trip(image, section(image, ".text"));
    const auto& bss = section(image, ".bss");
    check(bss.virtual_range && !bss.file_bytes && va_to_file_offset(image, bss.virtual_range->offset).empty(),
        "ELF NOBITS occupies memory only");

    const FileSource object(fixtures / "sample-elf-rel.bin");
    const auto relocatable = inspect_executable(object, object.extent());
    const auto& object_image = one_image(relocatable, ExecutableFormat::elf);
    check(object_image.relocatable && object_image.mappings.empty() && !object_image.image_base,
        "ELF relocatable object has no loaded address map");
    const auto symbol = std::ranges::find(object_image.symbols, "cy_entry", &ExecutableSymbol::name);
    check(symbol != object_image.symbols.end() && symbol->defined && !symbol->virtual_address,
        "ELF relocatable symbol retains its raw section-relative value");
}

void check_macho_image(const ExecutableImage& image) {
    check(image.bits == 64 && !image.relocatable, "Mach-O is a linked 64-bit image");
    check(image.libraries == std::vector<std::string>{"@rpath/libcyexample.dylib"}, "Mach-O dependent library");
    const auto imported = std::ranges::find(image.imports, "_supplied_data", &ExecutableImport::name);
    check(imported != image.imports.end() && imported->library == "@rpath/libcyexample.dylib"
        && imported->slot_address && !va_to_file_offset(image, *imported->slot_address).empty(),
        "Mach-O bind slot and provider");
    const auto& text = section(image, "__text");
    check_round_trip(image, text);
    check(image.image_base == 0x100000000ull && image.entry_point == text.virtual_range->offset,
        "Mach-O preferred image base and LC_MAIN virtual entry point");
    check(std::ranges::any_of(image.symbols, [&](const auto& symbol) {
        return symbol.name == "_cy_entry" && symbol.table == SymbolTable::export_table
            && symbol.virtual_address == text.virtual_range->offset;
    }), "Mach-O export trie provides preferred virtual address");
    const auto& bss = section(image, "__common");
    check(bss.virtual_range && !bss.file_bytes && va_to_file_offset(image, bss.virtual_range->offset).empty(),
        "Mach-O zero-fill section has no file backing");
}

void put_be(Bytes& bytes, std::size_t offset, Offset value, unsigned width) {
    for (unsigned i = 0; i < width; ++i) {
        bytes[offset + i] = static_cast<std::uint8_t>(value >> (8 * (width - i - 1)));
    }
}

void test_macho(const std::filesystem::path& fixtures) {
    const FileSource x64(fixtures / "sample-macho-x86_64.bin");
    const FileSource arm64(fixtures / "sample-macho-arm64.bin");
    const auto info = inspect_executable(x64, x64.extent());
    check_macho_image(one_image(info, ExecutableFormat::macho));
    const auto first = read_bytes(x64, x64.extent(), 1 << 20);
    const auto second = read_bytes(arm64, arm64.extent(), 1 << 20);

    constexpr Offset prefix = 37;
    constexpr Offset x64_position = 4096;
    constexpr Offset arm64_position = 32768;
    for (const bool fat64 : {false, true}) {
        Bytes evidence(static_cast<std::size_t>(prefix + arm64_position + second.size()), 0);
        put_be(evidence, prefix, fat64 ? 0xcafebabf : 0xcafebabe, 4);
        put_be(evidence, prefix + 4, 2, 4);
        const auto width = fat64 ? 8u : 4u;
        auto record = static_cast<std::size_t>(prefix + 8);
        for (const auto architecture : std::array{std::uint32_t{0x01000007}, std::uint32_t{0x0100000c}}) {
            const bool is_x64 = architecture == 0x01000007;
            const auto address = is_x64 ? x64_position : arm64_position;
            const auto& content = is_x64 ? first : second;
            put_be(evidence, record, architecture, 4);
            put_be(evidence, record + 4, is_x64 ? 3 : 0, 4);
            put_be(evidence, record + 8, address, width);
            put_be(evidence, record + 8 + width, content.size(), width);
            put_be(evidence, record + 8 + 2 * width, is_x64 ? 12 : 14, 4);
            std::ranges::copy(content, evidence.begin() + static_cast<std::ptrdiff_t>(prefix + address));
            record += fat64 ? 32 : 20;
        }
        const MemorySource source(evidence);
        const Range selected{prefix, evidence.size() - prefix};
        const auto universal = inspect_executable(source, selected);
        check(universal.universal && universal.format == ExecutableFormat::macho && universal.images.size() == 2,
            "Universal Mach-O image table");
        check(universal.images[0].bytes == Range{prefix + x64_position, first.size()}
            && universal.images[1].bytes == Range{prefix + arm64_position, second.size()},
            "Mach-O universal slice coordinates preserve the original source offset");
        for (const auto& image : universal.images) {
            check_macho_image(image);
            const auto& text = section(image, "__text");
            check(text.file_bytes && image.bytes.contains(*text.file_bytes), "Mach-O section is inside its own slice");
            check(file_offset_to_va(image, prefix).empty(), "Universal container header has no image VA");
        }
        if (capstone_available()) {
            for (std::size_t index = 0; index < universal.images.size(); ++index) {
                const auto& image = universal.images[index];
                const auto& text = section(image, "__text");
                const auto text_index = static_cast<std::size_t>(&text - image.sections.data());
                const auto result = disassemble_section(source, universal, index, text_index, {.max_instructions = 1});
                check(result.instructions.size() == 1
                    && result.instructions.front().file_bytes.offset == text.file_bytes->offset
                    && result.instructions.front().virtual_address == text.virtual_range->offset,
                    "Mach-O disassembly preserves the universal slice offset and preferred VA");
            }
        }
        expect(ErrorCode::limit_exceeded, [&] { (void)inspect_executable(source, selected, {.max_images = 1}); });
    }
}

} // namespace

int main(int argc, char** argv) {
    try {
        test_mapping_helper();
        if (!lief_available()) {
            const Bytes bytes{'M', 'Z', 0, 0};
            const MemorySource source(bytes);
            expect(ErrorCode::unsupported, [&] { (void)inspect_executable(source, source.extent()); });
            return 0;
        }
        check(argc == 2, "Executable fixtures directory is required");
        const std::filesystem::path fixtures(argv[1]);
        test_pe(fixtures);
        test_elf(fixtures);
        test_macho(fixtures);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
