#include <cybinarylab/cybinarylab.hpp>

#include <algorithm>
#include <iostream>
#include <utility>

namespace {

using namespace cybinarylab;

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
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

ExecutableInfo metadata(Range range) {
    ExecutableInfo result{};
    result.format = ExecutableFormat::elf;
    result.bytes = range;
    ExecutableImage image{};
    image.bytes = range;
    image.architecture_code = 62;
    image.bits = 64;
    image.sections.push_back({".text", {}, range, Range{0x4000, range.length}, 4, true});
    result.images.push_back(std::move(image));
    return result;
}

void test_ranges_and_limits() {
    constexpr Offset code_start = 5;
    constexpr std::size_t block = 64 * 1024;
    constexpr std::size_t trailing_nops = 32;
    Bytes bytes(code_start + block - 1, 0x90);
    bytes.insert(bytes.end(), {0x48, 0x31, 0xc0, 0xc3}); // xor rax, rax; ret
    bytes.insert(bytes.end(), trailing_nops, 0x90);
    bytes.push_back(0x0f); // Incomplete opcode.
    const MemorySource source(bytes);
    const Range code{code_start, source.size() - code_start};
    const auto file = metadata(code);
    const auto result = disassemble_section(source, file, 0, 0, {.max_instructions = block + trailing_nops + 2});
    check(result.reason == DisassemblyStop::undecodable && result.next_offset == source.size() - 1,
        "Decoding stops at the incomplete opcode");
    check(result.instructions.size() == block + trailing_nops + 1,
        "An instruction can straddle the source read boundary");
    const auto& cross = result.instructions[block - 1];
    check(cross.file_bytes == Range{code_start + block - 1, 3} && cross.virtual_address == 0x4000 + block - 1
        && cross.bytes == Bytes{0x48, 0x31, 0xc0} && cross.mnemonic == "xor" && cross.operands == "rax, rax",
        "Instruction bytes, text, offset and virtual address");

    const Range tail{cross.file_bytes.offset, 4};
    const auto limited = disassemble_section(source, file, 0, 0, {.range = tail, .max_bytes = 2});
    check(limited.reason == DisassemblyStop::byte_limit && limited.next_offset == tail.offset
        && limited.instructions.empty(), "Byte budget preserves whole instructions");
    const auto page = disassemble_section(source, file, 0, 0, {.range = tail, .max_instructions = 1});
    check(page.reason == DisassemblyStop::instruction_limit && page.next_offset == tail.offset + 3,
        "Instruction limit supplies the next source offset");
    const auto resumed = disassemble_section(source, file, 0, 0, {.range = Range{*page.next_offset, 1}});
    check(resumed.reason == DisassemblyStop::complete && !resumed.next_offset && resumed.instructions.size() == 1
        && resumed.instructions.front().mnemonic == "ret", "Resume at an instruction boundary");
    const auto exact_budget = disassemble_section(source, file, 0, 0, {.range = tail, .max_bytes = 4});
    check(exact_budget.reason == DisassemblyStop::complete && exact_budget.instructions.size() == 2,
        "An exact byte budget can complete the range");
    const auto truncated = disassemble_section(source, file, 0, 0, {.range = Range{tail.offset, 2}});
    check(truncated.reason == DisassemblyStop::undecodable && truncated.instructions.empty(),
        "The decoder respects the requested range when its end splits an instruction");

    expect(ErrorCode::invalid_argument, [&] { (void)disassemble_section(source, file, 1, 0); });
    expect(ErrorCode::invalid_argument, [&] { (void)disassemble_section(source, file, 0, 1); });
    expect(ErrorCode::invalid_argument, [&] {
        (void)disassemble_section(source, file, 0, 0, {.range = Range{code_start - 1, 2}});
    });
    auto unsupported = file;
    unsupported.images[0].architecture_code = 0;
    expect(ErrorCode::unsupported, [&] { (void)disassemble_section(source, unsupported, 0, 0); });
    std::stop_source cancel;
    cancel.request_stop();
    expect(ErrorCode::cancelled, [&] { (void)disassemble_section(source, file, 0, 0, {}, cancel.get_token()); });
}

void test_architectures() {
    const auto decode = [](const Bytes& bytes, ExecutableFormat format, std::uint32_t machine,
        unsigned bits, ArmMode arm = ArmMode::automatic, std::uint32_t flags = 0) {
        const MemorySource source(bytes);
        auto file = metadata(source.extent());
        file.format = format;
        auto& image = file.images[0];
        image.architecture_code = machine;
        image.bits = bits;
        image.architecture_flags = flags;
        return disassemble_section(source, file, 0, 0, {.arm_mode = arm});
    };
    const auto x86 = decode({0x40, 0xc3}, ExecutableFormat::pe, 0x014c, 32);
    check(x86.instructions.size() == 2 && x86.instructions.front().mnemonic == "inc", "x86-32 mode");
    const auto arm = decode({0x1e, 0xff, 0x2f, 0xe1}, ExecutableFormat::elf, 40, 32, ArmMode::arm);
    check(arm.instructions.size() == 1 && arm.instructions.front().mnemonic == "bx", "Explicit ARM mode for ELF");
    const auto thumb = decode({0x70, 0x47}, ExecutableFormat::pe, 0x01c4, 32);
    check(thumb.instructions.size() == 1 && thumb.instructions.front().mnemonic == "bx", "Thumb mode for PE ARMNT");
    expect(ErrorCode::unsupported, [&] {
        (void)decode({0x70, 0x47}, ExecutableFormat::elf, 40, 32);
    });
    for (const auto bits : {32u, 64u}) {
        const auto riscv = decode({0x01, 0x00, 0x13, 0x05, 0x15, 0x00}, ExecutableFormat::elf,
            243, bits, ArmMode::automatic, 1);
        check(riscv.instructions.size() == 2 && riscv.instructions[0].file_bytes.length == 2
            && riscv.instructions[1].file_bytes.length == 4, "RISC-V mixed instruction widths");
    }
}

std::size_t section_index(const ExecutableImage& image, std::string_view name) {
    const auto found = std::ranges::find(image.sections, name, &ExecutableSection::name);
    check(found != image.sections.end(), "Missing fixture section");
    return static_cast<std::size_t>(found - image.sections.begin());
}

void test_fixture(const std::filesystem::path& file, std::string_view code_name, bool arm64 = false) {
    const FileSource input(file);
    const auto content = read_bytes(input, input.extent(), 1ull << 20);
    constexpr Offset prefix = 23;
    Bytes embedded(prefix, 0xff);
    embedded.insert(embedded.end(), content.begin(), content.end());
    const MemorySource source(embedded);
    const auto info = inspect_executable(source, {prefix, content.size()});
    const auto& image = info.images.front();
    const auto index = section_index(image, code_name);
    const auto& code = image.sections[index];
    check(code.executable && code.file_bytes && code.file_bytes->offset > prefix,
        "LIEF identifies code inside an embedded executable");
    const auto result = disassemble_section(source, info, 0, index);
    check(!result.instructions.empty() && result.bytes.offset == code.file_bytes->offset,
        "Instructions begin at the executable section's original file offset");
    if (info.format == ExecutableFormat::pe) {
        check(result.bytes.length == code.virtual_range->length && result.bytes.length < code.file_bytes->length,
            "PE file alignment padding is outside the decoded range");
    }
    Offset position = result.bytes.offset;
    for (const auto& instruction : result.instructions) {
        check(instruction.file_bytes.offset == position && result.bytes.contains(instruction.file_bytes)
            && instruction.bytes == read_bytes(source, instruction.file_bytes, 15) && !instruction.mnemonic.empty(),
            "Instructions retain the exact bytes from the source");
        if (arm64) check(instruction.file_bytes.length == 4, "AArch64 instruction width");
        if (image.relocatable) {
            check(!instruction.virtual_address, "Relocatable object has no preferred virtual addresses");
        } else {
            const auto addresses = file_offset_to_va(image, position);
            check(instruction.virtual_address && std::ranges::find(addresses, *instruction.virtual_address) != addresses.end(),
                "Instruction virtual address agrees with the executable mapping");
        }
        position += instruction.file_bytes.length;
    }
    const auto noncode = std::ranges::find_if(image.sections, [](const auto& section) {
        return !section.executable && section.file_bytes.has_value();
    });
    check(noncode != image.sections.end(), "Fixture has a file-backed non-executable section");
    expect(ErrorCode::invalid_argument, [&] {
        (void)disassemble_section(source, info, 0, static_cast<std::size_t>(noncode - image.sections.begin()));
    });
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (!capstone_available()) {
            const Bytes bytes{0x90};
            const MemorySource source(bytes);
            expect(ErrorCode::unsupported, [&] { (void)disassemble_section(source, metadata(source.extent()), 0, 0); });
            return 0;
        }
        test_ranges_and_limits();
        test_architectures();
        if (lief_available()) {
            check(argc == 2, "Executable fixtures directory is required");
            const std::filesystem::path dir(argv[1]);
            test_fixture(dir / "sample-pe.bin", ".text");
            test_fixture(dir / "sample-elf.bin", ".text");
            test_fixture(dir / "sample-elf-rel.bin", ".text");
            test_fixture(dir / "sample-macho-x86_64.bin", "__text");
            test_fixture(dir / "sample-macho-arm64.bin", "__text", true);
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
