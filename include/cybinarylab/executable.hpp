#pragma once

#include <cybinarylab/source.hpp>

#include <optional>

namespace cybinarylab {

enum class ExecutableFormat { pe, elf, macho };
enum class SymbolTable { static_table, dynamic_table, export_table };

struct ExecutableSection {
    std::string name;
    std::string segment; // Mach-O segment name, when present.
    std::optional<Range> file_bytes;
    std::optional<Range> virtual_range;
    std::uint64_t flags{}; // Raw flags in the executable format.
    bool executable{};
};

struct ExecutableImport {
    std::string name;
    std::string library; // Empty if the file does not identify the provider.
    std::string version;
    std::optional<std::uint32_t> ordinal; // PE imports by ordinal.
    std::optional<Offset> slot_address;
    bool delayed{};
};

struct ExecutableSymbol {
    std::string name;
    SymbolTable table{};
    Offset raw_value{};
    std::optional<Offset> virtual_address;
    std::optional<Offset> size;
    std::optional<std::uint32_t> ordinal;
    bool defined{};
    std::string forward_target;
};

struct ExecutableMapping {
    Range file_bytes; // Source coordinates, including an outer range or universal slice offset.
    Offset virtual_address{}; // Preferred address of the first byte.
};

struct ExecutableImage {
    Range bytes;
    std::string architecture;
    std::uint32_t architecture_code{};
    std::uint32_t architecture_subtype{};
    unsigned bits{};
    bool relocatable{};
    std::optional<Offset> image_base;
    std::optional<Offset> entry_point;
    std::vector<ExecutableSection> sections;
    std::vector<std::string> libraries;
    std::vector<ExecutableImport> imports;
    std::vector<ExecutableSymbol> symbols;
    std::vector<ExecutableMapping> mappings;
    ByteOrder instruction_byte_order{ByteOrder::little_endian};
    std::uint32_t architecture_flags{}; // ELF e_flags, when present.
};

struct ExecutableInfo {
    ExecutableFormat format{};
    Range bytes;
    bool universal{};
    std::vector<ExecutableImage> images;
};

struct ExecutableLimits {
    Offset max_input_bytes{128ull << 20};
    std::size_t max_images{16};
    std::size_t max_records{262'144}; // Total normalized records across the images.
};

[[nodiscard]] CYBINARYLAB_EXPORT bool lief_available() noexcept;
[[nodiscard]] CYBINARYLAB_EXPORT ExecutableInfo inspect_executable(
    const ByteSource& source, Range range, ExecutableLimits limits = {}, std::stop_token stop = {});

// Results are sorted and deduplicated. An empty result means no file-backed mapping;
// multiple results preserve overlapping mappings. Addresses do not include ASLR.
[[nodiscard]] CYBINARYLAB_EXPORT std::vector<Offset> file_offset_to_va(
    const ExecutableImage& image, Offset offset);
[[nodiscard]] CYBINARYLAB_EXPORT std::vector<Offset> va_to_file_offset(
    const ExecutableImage& image, Offset address);

} // namespace cybinarylab
