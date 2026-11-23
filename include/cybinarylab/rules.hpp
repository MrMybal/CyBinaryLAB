#pragma once

#include <cybinarylab/source.hpp>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace cybinarylab {

// A native engine for a subset of the YARA rule language, with no external dependency.
//
// Supported: `import`-free rule files with comments; `private` and `global` rules; tags;
// `meta:`; text strings with `nocase`, `ascii`, `wide` and `fullword`; hex strings with
// nibble wildcards and bounded jumps `[n]`, `[n-m]`; conditions with `and`, `or`, `not`,
// parentheses, `true`, `false`, `$a`, `#a`, `$a at N`, `$a in (N..M)`, `any|all|N of them`,
// `any|all|N of ($a, $b*)`, references to earlier rules, `filesize`, integers with KB and MB
// suffixes, `+ -`, the comparisons `== != < <= > >=` and `uint8/16/32`, `int8/16/32` with
// their `be` variants. Anything else (regular expressions, modules, hex alternatives,
// unbounded jumps, `xor`, `base64`, `for`, `@a[i]`, `!a[i]`, `entrypoint`) is rejected with an
// error that names the line, never silently ignored.
//
// Offsets in conditions (`at`, `in`, `uintN`) and `filesize` refer to the scanned range;
// reported string ranges are in source coordinates.

struct RuleStringMatch {
    std::string identifier;
    Range bytes;
};

struct RuleMatch {
    std::string rule;
    std::vector<std::string> tags;
    std::vector<std::pair<std::string, std::string>> meta;
    std::vector<RuleStringMatch> strings; // Up to max_reported_per_string per string.
};

struct RuleScanOptions {
    std::size_t max_matches_per_string{10'000}; // Counted for #a and N of; further hits are ignored.
    std::size_t max_reported_per_string{64};
};

struct RuleScanResult {
    std::vector<RuleMatch> matches;
    bool complete{true}; // False when a string reached max_matches_per_string.
};

class CYBINARYLAB_EXPORT RuleSet {
public:
    // Throws Error(invalid_format) with the line number for a syntax or unsupported feature.
    explicit RuleSet(std::string_view text);
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] std::vector<std::string> names() const;
    [[nodiscard]] RuleScanResult scan(const ByteSource& source, Range range, RuleScanOptions options = {},
        std::stop_token stop = {}) const;

private:
    struct State;
    std::shared_ptr<const State> state_;
};

} // namespace cybinarylab
