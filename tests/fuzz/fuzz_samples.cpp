// Sample decoding and steganalysis statistics: decode_samples, bit_statistics, rs_statistics
// (plus bit_plane and extract_bits on the decoded samples).

#include "fuzz_common.hpp"

#include <cybinarylab/steganalysis.hpp>

#include <algorithm>

namespace {

using namespace cybinarylab;

void analyze(const Samples& samples, std::uint8_t selector) {
    const auto channels = static_cast<std::uint32_t>(std::min<std::size_t>(samples.channels.size(), 4));
    for (std::uint32_t channel = 0; channel < channels; ++channel) {
        for (const std::uint8_t bit : {std::uint8_t{0}, std::uint8_t{1},
                 static_cast<std::uint8_t>(samples.bits_per_sample == 0 ? 0 : samples.bits_per_sample - 1)}) {
            fuzz::guard([&] {
                const auto stats = bit_statistics(samples, channel, bit);
                fuzz::expect(stats.zeros + stats.ones == samples.columns * samples.rows,
                    "bit_statistics does not count every position");
            });
        }
        fuzz::guard([&] { (void)rs_statistics(samples, channel); });
    }
    // Out-of-range channel and bit must be rejected, not read.
    fuzz::guard([&] { (void)bit_statistics(samples, channels + 7, 0); });
    fuzz::guard([&] { (void)bit_statistics(samples, 0, 17); });
    fuzz::guard([&] { (void)rs_statistics(samples, channels + 7); });
    fuzz::guard([&] { (void)bit_plane(samples, 0, 0); });
    fuzz::guard([&] {
        BitProfile profile;
        profile.channels.assign(1, 0);
        if (channels > 1) profile.channels.push_back(channels - 1);
        profile.bit = selector & 1u;
        profile.traversal = (selector & 2u) ? Traversal::columns : Traversal::rows;
        profile.order = (selector & 4u) ? BitOrder::least_significant_first : BitOrder::most_significant_first;
        profile.skip_positions = selector >> 4;
        profile.max_bytes = 512;
        (void)extract_bits(samples, profile);
    });
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const MemorySource source(fuzz::input(data, size));
    SampleLimits limits;
    limits.max_samples = 1ull << 18;
    limits.max_encoded_bytes = 1ull << 20;
    limits.parse = fuzz::parse_limits();
    const auto selector = size == 0 ? std::uint8_t{0} : data[size - 1];
    fuzz::guard([&] { analyze(decode_samples(source, source.extent(), limits), selector); });
    return 0;
}
