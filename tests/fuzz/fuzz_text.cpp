// Text decoding: inspect_text in every encoding. The UTF-8 result must always be valid UTF-8
// and every replaced sequence must lie inside the requested range.

#include "fuzz_common.hpp"

#include <cybinarylab/hex.hpp>

#include <string>

namespace {

using namespace cybinarylab;

bool valid_utf8(const std::string& text) {
    for (std::size_t i = 0; i < text.size();) {
        const auto lead = static_cast<std::uint8_t>(text[i]);
        std::size_t width = 0;
        std::uint32_t scalar = 0;
        if (lead <= 0x7f) { width = 1; scalar = lead; }
        else if (lead >= 0xc2 && lead <= 0xdf) { width = 2; scalar = lead & 0x1fu; }
        else if (lead >= 0xe0 && lead <= 0xef) { width = 3; scalar = lead & 0x0fu; }
        else if (lead >= 0xf0 && lead <= 0xf4) { width = 4; scalar = lead & 0x07u; }
        else return false;
        if (text.size() - i < width) return false;
        for (std::size_t k = 1; k < width; ++k) {
            const auto next = static_cast<std::uint8_t>(text[i + k]);
            if ((next & 0xc0u) != 0x80u) return false;
            scalar = (scalar << 6) | (next & 0x3fu);
        }
        const std::uint32_t minimum[] = {0, 0, 0x80, 0x800, 0x10000};
        if (scalar < minimum[width] || scalar > 0x10ffff || (scalar >= 0xd800 && scalar <= 0xdfff)) return false;
        i += width;
    }
    return true;
}

void decode(const ByteSource& source, Range range) {
    for (const auto encoding : {TextEncoding::ascii, TextEncoding::utf8, TextEncoding::utf16_le,
             TextEncoding::utf16_be}) {
        fuzz::guard([&] {
            const auto text = inspect_text(source, range, encoding, 4096);
            fuzz::expect(valid_utf8(text.utf8), "inspect_text produced invalid UTF-8");
            Offset previous = range.offset;
            for (const auto invalid : text.invalid_sequences) {
                fuzz::expect(range.contains(invalid) && invalid.length != 0 && invalid.offset >= previous,
                    "inspect_text invalid sequence outside range or out of order");
                previous = invalid.offset + invalid.length;
            }
        });
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const MemorySource source(fuzz::input(data, size));
    decode(source, source.extent());
    if (size > 1) decode(source, {1, size - 1});
    // Above max_bytes the call must be rejected with an Error.
    if (size > 16) {
        fuzz::guard([&] { (void)inspect_text(source, source.extent(), TextEncoding::utf8, 16); });
    }
    return 0;
}
