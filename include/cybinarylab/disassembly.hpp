#pragma once

#include <cybinarylab/executable.hpp>

namespace cybinarylab {

enum class ArmMode { automatic, arm, thumb };
enum class DisassemblyStop { complete, byte_limit, instruction_limit, undecodable };

struct DisassemblyOptions {
    // Source coordinates, beginning at an instruction boundary in the section.
    std::optional<Range> range;
    Offset max_bytes{1ull << 20};
    std::size_t max_instructions{4096};
    ArmMode arm_mode{ArmMode::automatic}; // Only applies to 32-bit ARM.
};

struct Instruction {
    Range file_bytes;
    std::optional<Offset> virtual_address; // Preferred address before ASLR, if available.
    Bytes bytes;
    std::string mnemonic;
    std::string operands;
};

struct DisassemblyResult {
    Range bytes; // Requested file-backed range, including any bytes still pending.
    std::vector<Instruction> instructions;
    DisassemblyStop reason{DisassemblyStop::complete};
    std::optional<Offset> next_offset; // First byte pending after a partial result.
};

[[nodiscard]] CYBINARYLAB_EXPORT bool capstone_available() noexcept;

// Analyze one executable section. The source must be the one used to inspect the image.
[[nodiscard]] CYBINARYLAB_EXPORT DisassemblyResult disassemble_section(
    const ByteSource& source, const ExecutableInfo& executable, std::size_t image_index,
    std::size_t section_index, DisassemblyOptions options = {}, std::stop_token stop = {});

} // namespace cybinarylab
