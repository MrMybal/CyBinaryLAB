// Fragment carving: find_fragment_headers then recover_fragmented_blocks on each header.
//
// The last input byte selects the block geometry (bits 0-1) and allow_structure_only (bit 2),
// so that seeds keep their leading magic. The block size grows with the input so that the
// candidate list stays within max_candidates.

#include "fuzz_common.hpp"

#include <cybinarylab/fragments.hpp>

#include <algorithm>

namespace {

using namespace cybinarylab;

constexpr std::size_t max_headers_tried = 2;

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size == 0) return 0;
    const MemorySource source(fuzz::input(data, size));
    const auto selector = data[size - 1];

    FragmentOptions options;
    options.parse = fuzz::parse_limits();
    options.max_fragments = 3;
    options.max_attempts = 64;
    options.max_results = 4;
    options.max_candidates = 64;
    options.max_reconstructed_bytes = 256ull << 10;
    options.max_examined_bytes = 4ull << 20;
    options.max_decoded_zip_bytes = 256ull << 10;
    options.allow_structure_only = (selector & 4u) != 0;

    const Offset block_size = std::max<Offset>(Offset{16} << (selector & 3u), (size + 47) / 48);
    fuzz::guard([&] {
        const auto headers = find_fragment_headers(source, source.extent(), block_size, 4096);
        std::size_t tried = 0;
        for (const auto& header : headers.hits) {
            fuzz::expect_inside(source, header.block, "fragment header block outside source");
            if (tried++ == max_headers_tried) break;
            fuzz::guard([&] {
                const auto search = recover_fragmented_blocks(source, source.extent(), header, block_size, options);
                for (const auto& recovery : search.recoveries) {
                    Offset logical = 0;
                    for (const auto& extent : recovery.extents) {
                        fuzz::expect_inside(source, extent.physical, "recovered extent outside source");
                        fuzz::expect(extent.logical.offset == logical && extent.logical.length == extent.physical.length,
                            "recovered extents are not contiguous in logical order");
                        logical += extent.logical.length;
                    }
                    fuzz::expect(logical == recovery.size, "recovered extents do not cover the recovery");
                }
            });
        }
    });
    return 0;
}
