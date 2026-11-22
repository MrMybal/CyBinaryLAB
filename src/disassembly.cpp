#include <cybinarylab/disassembly.hpp>

#include "detail.hpp"

#ifdef CYBINARYLAB_HAS_CAPSTONE
#include <capstone/capstone.h>

#include <utility>
#endif

namespace cybinarylab {
namespace {

#ifdef CYBINARYLAB_HAS_CAPSTONE

using namespace detail;

enum class Cpu { x86, x64, arm, thumb, arm_or_thumb, arm64, riscv, unknown };

Cpu image_cpu(ExecutableFormat format, std::uint32_t machine) {
    switch (format) {
    case ExecutableFormat::pe:
        switch (machine) {
        case 0x014c: return Cpu::x86;
        case 0x8664: return Cpu::x64;
        case 0x01c0: return Cpu::arm;
        case 0x01c2:
        case 0x01c4: return Cpu::thumb;
        case 0xaa64: return Cpu::arm64;
        }
        break;
    case ExecutableFormat::elf:
        switch (machine) {
        case 3: return Cpu::x86;
        case 62: return Cpu::x64;
        case 40: return Cpu::arm_or_thumb;
        case 183: return Cpu::arm64;
        case 243: return Cpu::riscv;
        }
        break;
    case ExecutableFormat::macho:
        switch (machine) {
        case 7: return Cpu::x86;
        case 0x01000007: return Cpu::x64;
        case 12: return Cpu::arm_or_thumb;
        case 0x0100000c:
        case 0x0200000c: return Cpu::arm64;
        }
        break;
    }
    return Cpu::unknown;
}

struct DecoderMode {
    cs_arch architecture;
    cs_mode mode;
    std::size_t max_instruction_bytes;
};

DecoderMode decoder_mode(ExecutableFormat format, const ExecutableImage& image, ArmMode arm_mode) {
    auto cpu = image_cpu(format, image.architecture_code);
    if (cpu == Cpu::arm || cpu == Cpu::thumb || cpu == Cpu::arm_or_thumb) {
        if (arm_mode == ArmMode::arm) cpu = Cpu::arm;
        if (arm_mode == ArmMode::thumb) cpu = Cpu::thumb;
    }
    const auto order = image.instruction_byte_order == ByteOrder::big_endian
        ? CS_MODE_BIG_ENDIAN : CS_MODE_LITTLE_ENDIAN;
    switch (cpu) {
    case Cpu::x86: return {CS_ARCH_X86, CS_MODE_32, 15};
    case Cpu::x64: return {CS_ARCH_X86, CS_MODE_64, 15};
    case Cpu::arm: return {CS_ARCH_ARM, order, 4};
    case Cpu::thumb: return {CS_ARCH_ARM, static_cast<cs_mode>(order | CS_MODE_THUMB), 4};
    case Cpu::arm64: return {CS_ARCH_ARM64, order, 4};
    case Cpu::riscv: {
        require(image.bits == 32 || image.bits == 64, ErrorCode::unsupported, "Unsupported RISC-V word size");
        const auto width = image.bits == 64 ? CS_MODE_RISCV64 : CS_MODE_RISCV32;
        constexpr std::uint32_t riscv_compressed = 0x1;
        const auto compressed = (image.architecture_flags & riscv_compressed) != 0 ? CS_MODE_RISCVC : 0;
        return {CS_ARCH_RISCV, static_cast<cs_mode>(order | width | compressed), 4};
    }
    case Cpu::arm_or_thumb:
        throw Error(ErrorCode::unsupported, "Select Arm or Thumb for the selected 32-bit ELF or Mach-O range");
    case Cpu::unknown:
        throw Error(ErrorCode::unsupported, "Executable architecture is not supported for disassembly");
    }
    throw Error(ErrorCode::unsupported, "Unsupported Capstone mode");
}

class Decoder {
public:
    explicit Decoder(DecoderMode mode) {
        require(!cs_support(CS_SUPPORT_DIET), ErrorCode::unsupported, "Capstone build omits instruction text (diet)");
        const auto status = cs_open(mode.architecture, mode.mode, &handle_);
        if (status != CS_ERR_OK) {
            const auto code = status == CS_ERR_ARCH || status == CS_ERR_MODE
                ? ErrorCode::unsupported : ErrorCode::backend_failed;
            throw Error(code, std::string("Could not open Capstone: ") + cs_strerror(status));
        }
        instruction_ = cs_malloc(handle_);
        if (!instruction_) {
            cs_close(&handle_);
            throw Error(ErrorCode::backend_failed, "Could not allocate a Capstone instruction");
        }
    }

    ~Decoder() {
        cs_free(instruction_, 1);
        cs_close(&handle_);
    }

    Decoder(const Decoder&) = delete;
    Decoder& operator=(const Decoder&) = delete;

    const cs_insn* decode(std::span<const std::uint8_t> bytes, Offset address) {
        const auto* cursor = bytes.data();
        auto size = bytes.size();
        if (!cs_disasm_iter(handle_, &cursor, &size, &address, instruction_)) {
            const auto status = cs_errno(handle_);
            if (status != CS_ERR_OK) {
                throw Error(ErrorCode::backend_failed, std::string("Capstone failed: ") + cs_strerror(status));
            }
            return nullptr;
        }
        require(instruction_->size != 0 && instruction_->size <= bytes.size(), ErrorCode::backend_failed,
            "Capstone returned an invalid instruction length");
        return instruction_;
    }

private:
    csh handle_{};
    cs_insn* instruction_{};
};

#endif

} // namespace

bool capstone_available() noexcept {
#ifdef CYBINARYLAB_HAS_CAPSTONE
    return !cs_support(CS_SUPPORT_DIET);
#else
    return false;
#endif
}

DisassemblyResult disassemble_section(const ByteSource& source, const ExecutableInfo& executable,
    std::size_t image_index, std::size_t section_index, DisassemblyOptions options, std::stop_token stop) {
    detail::check_stop(stop);
#ifndef CYBINARYLAB_HAS_CAPSTONE
    (void)source;
    (void)executable;
    (void)image_index;
    (void)section_index;
    (void)options;
    throw Error(ErrorCode::unsupported, "This build does not include Capstone");
#else
    require(image_index < executable.images.size(), ErrorCode::invalid_argument, "Executable image index out of range");
    const auto& image = executable.images[image_index];
    require(section_index < image.sections.size(), ErrorCode::invalid_argument, "Executable section index out of range");
    const auto& section = image.sections[section_index];
    require(section.executable && section.file_bytes.has_value(), ErrorCode::invalid_argument,
        "Select a file-backed executable section");
    auto code = *section.file_bytes;
    check_range(source, code);
    require(executable.bytes.contains(image.bytes) && image.bytes.contains(code), ErrorCode::invalid_argument,
        "Executable section is outside its image");
    const auto memory = image.relocatable ? std::nullopt : section.virtual_range;
    if (memory) {
        code.length = std::min(code.length, memory->length);
        require(code.length == 0 || code.length - 1 <= std::numeric_limits<Offset>::max() - memory->offset,
            ErrorCode::invalid_argument, "Executable section address range overflows");
    }

    const auto range = options.range.value_or(code);
    require(code.contains(range), ErrorCode::invalid_argument, "Disassembly range is outside the executable section");
    DisassemblyResult result{range, {}, DisassemblyStop::complete, {}};
    if (range.length == 0) return result;

    const auto mode = decoder_mode(executable.format, image, options.arm_mode);
    Decoder decoder(mode);
    const auto end = range.offset + range.length;
    const auto budget_end = range.offset + std::min(range.length, options.max_bytes);
    auto position = range.offset;
    Bytes window;
    Offset window_start = position;
    while (position < end) {
        check_stop(stop);
        if (position >= budget_end) {
            result.reason = DisassemblyStop::byte_limit;
            break;
        }
        if (result.instructions.size() >= options.max_instructions) {
            result.reason = DisassemblyStop::instruction_limit;
            break;
        }
        const auto lookahead = static_cast<std::size_t>(std::min<Offset>(end - position, mode.max_instruction_bytes));
        auto window_index = static_cast<std::size_t>(position - window_start);
        if (window.size() - window_index < lookahead) {
            const auto count = std::min<Offset>(block_size, budget_end - position);
            const auto extra = std::min<Offset>(mode.max_instruction_bytes - 1, end - position - count);
            window.resize(static_cast<std::size_t>(count + extra));
            source.read(position, window);
            window_start = position;
            window_index = 0;
        }
        const auto bytes = std::span<const std::uint8_t>(window).subspan(window_index, lookahead);
        const auto relative = position - code.offset;
        std::optional<Offset> address;
        if (memory) address = memory->offset + relative;
        const auto* decoded = decoder.decode(bytes, address.value_or(relative));
        if (!decoded) {
            result.reason = DisassemblyStop::undecodable;
            break;
        }
        if (decoded->size > budget_end - position) {
            result.reason = DisassemblyStop::byte_limit;
            break;
        }
        const auto encoding = bytes.first(decoded->size);
        result.instructions.push_back({{position, decoded->size}, address, Bytes(encoding.begin(), encoding.end()),
            decoded->mnemonic, decoded->op_str});
        position += decoded->size;
    }
    if (position < end) result.next_offset = position;
    return result;
#endif
}

} // namespace cybinarylab
