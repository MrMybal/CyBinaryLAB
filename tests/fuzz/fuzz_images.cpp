// PNG / BMP / WAV structure parsers: inspect_png, inspect_bmp, inspect_wave.

#include "fuzz_common.hpp"

namespace {

using namespace cybinarylab;

void run(const ByteSource& source, Range available) {
    const auto limits = fuzz::parse_limits();
    fuzz::guard([&] {
        const auto png = inspect_png(source, available, limits);
        fuzz::expect(available.contains(png.bytes), "PNG extent outside available bytes");
        for (const auto& chunk : png.chunks) {
            fuzz::expect(png.bytes.contains(chunk.record) && chunk.record.contains(chunk.data),
                "PNG chunk outside its image");
        }
    });
    fuzz::guard([&] {
        const auto bmp = inspect_bmp(source, available);
        fuzz::expect(available.contains(bmp.bytes) && bmp.bytes.contains(bmp.pixels),
            "BMP pixels outside the bitmap");
    });
    fuzz::guard([&] {
        const auto wave = inspect_wave(source, available, limits);
        fuzz::expect(available.contains(wave.bytes) && wave.bytes.contains(wave.samples),
            "WAV samples outside the file");
        for (const auto& chunk : wave.chunks) {
            fuzz::expect(wave.bytes.contains(chunk.record) && chunk.record.contains(chunk.data),
                "WAV chunk outside its file");
        }
    });
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const MemorySource source(fuzz::input(data, size));
    run(source, source.extent());
    // A non-zero available.offset exercises the relative offset arithmetic.
    if (size > 1) {
        const SliceSource slice(source, {1, size - 1});
        run(slice, {0, slice.size()});
        run(source, {1, size - 1});
    }
    return 0;
}
