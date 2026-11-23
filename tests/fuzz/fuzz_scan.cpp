// Signature carving: SignatureScanner::scan / identify followed by annotate_detection.

#include "fuzz_common.hpp"

#include <cybinarylab/hex.hpp>
#include <cybinarylab/scan.hpp>

#include <string_view>
#include <vector>

namespace {

using namespace cybinarylab;
using namespace std::string_view_literals;

constexpr std::size_t max_annotated = 16;

const SignatureScanner& scanner() {
    // A custom embedded rule with a non-zero relative offset exercises the rule arithmetic.
    static const SignatureScanner instance{std::vector<SignatureRule>{
        {"fuzz-custom", {0xca, 0xfe, 0xba, 0xbe}, 4, {"bin"}, true},
    }};
    return instance;
}

void check_annotation(const HexAnnotation& node, unsigned depth) {
    fuzz::expect(depth < 64, "annotation tree too deep");
    for (const auto& child : node.children) {
        fuzz::expect(node.bytes.contains(child.bytes), "annotation child outside its parent");
        check_annotation(child, depth + 1);
    }
}

void annotate(const ByteSource& source, const Detection& detection, ParseLimits limits) {
    fuzz::expect_inside(source, detection.signature, "detection signature outside source");
    if (detection.bytes) {
        fuzz::expect_inside(source, *detection.bytes, "detection extent outside source");
    }
    fuzz::guard([&] {
        const auto tree = annotate_detection(source, detection, limits);
        check_annotation(tree, 0);
    });
}

void run(const ByteSource& source, bool include_unverified) {
    const auto limits = fuzz::parse_limits();
    ScanOptions options;
    options.parse = limits;
    options.max_candidates = 256;
    options.max_hits = 64;
    options.include_unverified = include_unverified;
    options.max_total_validation_bytes = 4ull << 20;
    fuzz::guard([&] {
        const auto result = scanner().scan(source, source.extent(), options);
        std::size_t annotated = 0;
        for (const auto& hit : result.hits) {
            if (annotated++ == max_annotated) break;
            annotate(source, hit, limits);
            (void)extension_matches(hit, ".ZIP");
        }
    });
    fuzz::guard([&] {
        for (const auto& hit : scanner().identify(source, source.extent(), limits)) {
            annotate(source, hit, limits);
        }
    });
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const MemorySource source(fuzz::input(data, size));
    const bool include_unverified = size != 0 && (data[size - 1] & 1u) != 0;
    run(source, include_unverified);
    // Through a slice the annotations are projected back to the root source coordinates.
    if (size > 1) {
        const SliceSource slice(source, {1, size - 1});
        run(slice, !include_unverified);
    }
    return 0;
}
