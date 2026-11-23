// The YARA-subset rule engine: the input is split into rule text and scanned data.

#include "fuzz_common.hpp"

#include <cybinarylab/hashes.hpp>
#include <cybinarylab/rules.hpp>

#include <algorithm>
#include <string_view>

namespace {

using namespace cybinarylab;

// Rules that exercise every condition form against the fuzzed bytes.
constexpr std::string_view fixed_rules = R"(
rule text { strings: $a = "PK" $b = "MZ" nocase $c = "ab" wide fullword condition: any of them or #a > 2 }
rule hex { strings: $h = { 4D 5A ?? ?0 [0-8] 50 45 } condition: $h in (0..filesize) and uint16(0) == 0x5A4D }
rule mixed { strings: $x = "\x00\xff" $y = { FF [2-4] 00 } condition: 1 of ($x, $y) and not hex and filesize < 10MB }
)";

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const std::string_view text(reinterpret_cast<const char*>(data), size);
    const MemorySource source(fuzz::input(data, size));
    RuleScanOptions options;
    options.max_matches_per_string = 256;

    // 1. Fuzzed bytes scanned by fixed rules.
    fuzz::guard([&] {
        const RuleSet rules(fixed_rules);
        const auto result = rules.scan(source, source.extent(), options);
        for (const auto& match : result.matches) {
            for (const auto& hit : match.strings) fuzz::expect(source.extent().contains(hit.bytes), "Rule match outside source");
        }
    });

    // 2. Fuzzed rule text (up to the first NUL) scanned over the rest of the input.
    const auto split = std::min(text.find('\0'), text.size());
    fuzz::guard([&] {
        const RuleSet rules(text.substr(0, split));
        const Range rest{std::min<Offset>(split + 1, size), size - std::min<Offset>(split + 1, size)};
        const auto result = rules.scan(source, rest, options);
        for (const auto& match : result.matches) {
            for (const auto& hit : match.strings) fuzz::expect(rest.contains(hit.bytes), "Rule match outside scanned range");
        }
    });

    // 3. Digests never fail on valid ranges.
    const auto digests_of = digests(source, source.extent());
    fuzz::expect(digests_of.md5.size() == 32 && digests_of.sha1.size() == 40 && digests_of.sha256.size() == 64,
        "Digest lengths");
    return 0;
}
