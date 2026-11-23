// Executable inspection through LIEF: inspect_executable, then the address conversions.
// Built only when the library is configured with CYBINARYLAB_WITH_LIEF=ON. LIEF itself is a
// prebuilt dependency without coverage instrumentation, so the fuzzer only sees the edges of
// the CyBinaryLab normalization code; crashes inside LIEF are still findings.

#include "fuzz_common.hpp"

#include <cybinarylab/executable.hpp>

namespace {

using namespace cybinarylab;

constexpr std::size_t max_mappings_checked = 16;

void check_image(const ByteSource& source, const ExecutableInfo& info, const ExecutableImage& image) {
    fuzz::expect(info.bytes.contains(image.bytes), "executable image outside its file");
    for (const auto& section : image.sections) {
        if (section.file_bytes) fuzz::expect_inside(source, *section.file_bytes, "section bytes outside source");
    }
    std::size_t checked = 0;
    for (const auto& mapping : image.mappings) {
        fuzz::expect_inside(source, mapping.file_bytes, "executable mapping outside source");
        if (checked++ == max_mappings_checked) continue;
        for (const auto address : file_offset_to_va(image, mapping.file_bytes.offset)) {
            (void)va_to_file_offset(image, address);
        }
        (void)va_to_file_offset(image, mapping.virtual_address);
    }
    if (image.entry_point) (void)va_to_file_offset(image, *image.entry_point);
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (!lief_available()) return 0;
    const MemorySource source(fuzz::input(data, size));
    ExecutableLimits limits;
    limits.max_input_bytes = 4ull << 20;
    limits.max_images = 4;
    limits.max_records = 4096;
    fuzz::guard([&] {
        const auto info = inspect_executable(source, source.extent(), limits);
        fuzz::expect_inside(source, info.bytes, "executable extent outside source");
        for (const auto& image : info.images) check_image(source, info, image);
    });
    return 0;
}
