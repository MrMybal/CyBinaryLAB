// Partition tables and FAT file systems: inspect_partitions, inspect_fat.

#include "fuzz_common.hpp"

#include <cybinarylab/volumes.hpp>

namespace {

using namespace cybinarylab;

void run(const ByteSource& source, Range available) {
    fuzz::guard([&] {
        if (const auto table = inspect_partitions(source, available)) {
            for (const auto& partition : table->partitions) {
                fuzz::expect(available.contains(partition.bytes) || partition.bytes.length == 0,
                    "Partition range outside the available bytes");
            }
        }
    });
    fuzz::guard([&] {
        FatLimits limits;
        limits.max_entries = 512;
        limits.max_depth = 8;
        limits.max_chain = 4096;
        const auto volume = inspect_fat(source, available, limits);
        for (const auto& entry : volume.entries) {
            Offset total = 0;
            for (const auto& extent : entry.extents) {
                fuzz::expect(available.contains(extent), "FAT extent outside the volume");
                total += extent.length;
            }
            if (!entry.directory) fuzz::expect(total <= entry.size, "FAT extents longer than the file");
        }
    });
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const MemorySource source(fuzz::input(data, size));
    run(source, source.extent());
    if (size > 512) run(source, {1, size - 1});
    return 0;
}
