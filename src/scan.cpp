#include <cybinarylab/scan.hpp>

#include "detail.hpp"

#include <cmath>
#include <ranges>

namespace cybinarylab {
namespace {

using namespace detail;
using namespace std::string_view_literals;

SignatureRule rule(std::string format, std::string_view pattern,
    std::vector<std::string> extensions, bool embedded, Offset offset = 0) {
    return {std::move(format), {pattern.begin(), pattern.end()}, offset, std::move(extensions), embedded};
}

std::vector<SignatureRule> builtins() {
    return {
        rule("png", "\x89PNG\r\n\x1a\n"sv, {"png"}, true),
        rule("bmp", "BM"sv, {"bmp", "dib"}, true),
        rule("wav", "RIFF"sv, {"wav", "wave"}, true),
        rule("zip", "PK\x03\x04"sv, {"zip"}, false),
        rule("zip", "PK\x06\x06"sv, {"zip"}, false),
        rule("zip", "PK\x05\x06"sv, {"zip"}, true),
        rule("jpeg", "\xff\xd8\xff"sv, {"jpeg", "jpg", "jpe"}, true),
        rule("pdf", "%PDF-"sv, {"pdf"}, true),
        rule("elf", "\x7f" "ELF"sv, {}, false),
        rule("mz", "MZ"sv, {"exe", "com"}, false),
        rule("gif", "GIF87a"sv, {"gif"}, true),
        rule("gif", "GIF89a"sv, {"gif"}, true),
        rule("gzip", "\x1f\x8b\x08"sv, {"gz", "tgz"}, true),
        rule("7z", "7z\xbc\xaf\x27\x1c"sv, {"7z"}, true),
        rule("rar", "Rar!\x1a\x07\x00"sv, {"rar"}, true),
        rule("rar", "Rar!\x1a\x07\x01\x00"sv, {"rar"}, true),
        rule("ole", "\xd0\xcf\x11\xe0\xa1\xb1\x1a\xe1"sv, {"doc", "xls", "ppt", "msi"}, true)
    };
}

Verification verification(ErrorCode code) {
    switch (code) {
    case ErrorCode::truncated: return Verification::incomplete;
    case ErrorCode::unsupported: return Verification::unsupported;
    case ErrorCode::limit_exceeded: return Verification::limit_reached;
    case ErrorCode::integrity:
    case ErrorCode::invalid_format: return Verification::invalid;
    default: return Verification::signature;
    }
}

void describe_zip(Detection& detection, const ZipInfo& zip) {
    detection.offset = zip.bytes.offset;
    detection.bytes = zip.bytes;
    switch (zip.office_hint) {
    case OfficePackageHint::word:
        detection.detail = "Office Open XML word-processing layout";
        detection.extensions = {"zip", "docx", "docm", "dotx", "dotm"};
        break;
    case OfficePackageHint::spreadsheet:
        detection.detail = "Office Open XML spreadsheet layout";
        detection.extensions = {"zip", "xlsx", "xlsm", "xltx", "xltm"};
        break;
    case OfficePackageHint::presentation:
        detection.detail = "Office Open XML presentation layout";
        detection.extensions = {"zip", "pptx", "pptm", "ppsx", "ppsm", "potx", "potm"};
        break;
    case OfficePackageHint::none: break;
    }
}

std::optional<Detection> confirm(const ByteSource& source, Range available, const SignatureRule& rule,
    Offset position, ParseLimits limits, std::stop_token stop) {
    const auto start = position - rule.relative_offset;
    const Range candidate{start, available.length - (start - available.offset)};
    Detection detection{rule.format, start, {position, rule.pattern.size()}, Verification::signature,
        {}, rule.extensions, {}};
    try {
        if (rule.format == "png") {
            detection.bytes = inspect_png(source, candidate, limits, stop).bytes;
        } else if (rule.format == "bmp") {
            detection.bytes = inspect_bmp(source, candidate).bytes;
        } else if (rule.format == "wav") {
            if (candidate.length >= 12 && !is(record<4>(source, candidate, start + 8).data(), "WAVE")) {
                return std::nullopt;
            }
            detection.bytes = inspect_wave(source, candidate, limits, stop).bytes;
        } else if (rule.format == "zip") {
            if (rule.search_embedded) {
                describe_zip(detection, inspect_zip_at_end_record(source, available, position, limits, stop));
            } else {
                describe_zip(detection, inspect_zip(source, candidate, limits, stop));
            }
        } else if (rule.format == "mz" && candidate.length >= 64) {
            const auto dos = record<64>(source, candidate, start);
            const Offset pe = le32(dos.data() + 60);
            if (pe >= 64 && pe <= candidate.length && candidate.length - pe >= 24
                && is(record<4>(source, candidate, start + pe).data(), "PE\0\0"sv)) {
                detection.format = "pe";
                detection.extensions = {"exe", "dll", "sys", "ocx", "efi", "scr"};
                detection.signature = {start + pe, 4};
            }
        }
        if (detection.bytes) detection.verification = Verification::structure;
    } catch (const Error& error) {
        const auto status = verification(error.code());
        if (status == Verification::signature) throw;
        detection.verification = status;
        detection.detail = error.what();
    }
    return detection;
}

// Counts the bytes validations read and refuses reads past the scan's shared budget.
class BudgetSource final : public ByteSource {
public:
    BudgetSource(const ByteSource& source, Offset budget) : source_(source), remaining_(budget) {}
    [[nodiscard]] Offset size() const noexcept override { return source_.size(); }
    void read(Offset offset, std::span<std::uint8_t> destination) const override {
        if (destination.size() > remaining_) {
            exhausted_ = true;
            throw Error(ErrorCode::limit_exceeded, "Scan validation budget exhausted");
        }
        remaining_ -= destination.size();
        source_.read(offset, destination);
    }
    [[nodiscard]] bool exhausted() const noexcept { return exhausted_; }

private:
    const ByteSource& source_;
    mutable Offset remaining_;
    mutable bool exhausted_{};
};

std::string normalized_extension(std::string_view extension) {
    if (!extension.empty() && extension.front() == '.') extension.remove_prefix(1);
    std::string result(extension);
    for (auto& c : result) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return result;
}

} // namespace

SignatureScanner::SignatureScanner(std::vector<SignatureRule> additional_rules) : rules_(builtins()) {
    for (auto& candidate : additional_rules) {
        require(!candidate.format.empty() && candidate.format != "pe"
            && !std::ranges::any_of(rules_, [&](const SignatureRule& existing) {
                return existing.format == candidate.format;
            }) && !candidate.pattern.empty() && candidate.pattern.size() <= 4096,
            ErrorCode::invalid_argument, "Custom signature requires a unique format and 1 to 4096 bytes");
        for (auto& extension : candidate.extensions) extension = normalized_extension(extension);
        rules_.push_back(std::move(candidate));
    }
}

std::vector<Detection> SignatureScanner::identify(
    const ByteSource& source, Range available, ParseLimits limits, std::stop_token stop) const {
    check_range(source, available);
    check_stop(stop);
    std::vector<Detection> result;
    for (const auto& rule : rules_) {
        check_stop(stop);
        if (rule.relative_offset > available.length
            || rule.pattern.size() > available.length - rule.relative_offset) continue;
        const auto position = available.offset + rule.relative_offset;
        auto bytes = read_bytes(source, {position, rule.pattern.size()}, rule.pattern.size());
        if (bytes != rule.pattern) continue;
        if (auto match = confirm(source, available, rule, position, limits, stop)) {
            result.push_back(std::move(*match));
        }
    }
    return result;
}

ScanResult SignatureScanner::scan(
    const ByteSource& source, Range available, ScanOptions options, std::stop_token stop) const {
    check_range(source, available);
    check_stop(stop);
    std::array<std::vector<const SignatureRule*>, 256> by_first_byte;
    std::size_t overlap = 0;
    for (const auto& rule : rules_) {
        if (!rule.search_embedded) continue;
        by_first_byte[rule.pattern.front()].push_back(&rule);
        overlap = std::max(overlap, rule.pattern.size() - 1);
    }
    Bytes buffer(block_size + overlap);
    ScanResult result;
    std::size_t candidates = 0;
    const BudgetSource validation(source, options.max_total_validation_bytes);
    for (Offset scanned = 0; scanned < available.length && result.complete;) {
        check_stop(stop);
        const auto base = available.offset + scanned;
        const auto count = static_cast<std::size_t>(std::min<Offset>(block_size, available.length - scanned));
        const auto lookahead = static_cast<std::size_t>(
            std::min<Offset>(overlap, available.length - scanned - count));
        auto bytes = std::span(buffer).first(count + lookahead);
        source.read(base, bytes);
        for (std::size_t i = 0; i < count && result.complete; ++i) {
            for (const auto* rule : by_first_byte[bytes[i]]) {
                if (rule->relative_offset > scanned + i || rule->pattern.size() > bytes.size() - i
                    || !std::equal(rule->pattern.begin(), rule->pattern.end(), bytes.begin() + i)) continue;
                if (candidates == options.max_candidates) {
                    result.complete = false;
                    break;
                }
                ++candidates;
                auto match = confirm(validation, available, *rule, base + i, options.parse, stop);
                if (!match || (!options.include_unverified && match->verification != Verification::structure)) {
                    continue;
                }
                if (result.hits.size() == options.max_hits) {
                    result.complete = false;
                    break;
                }
                result.hits.push_back(std::move(*match));
            }
        }
        scanned += count;
    }
    if (validation.exhausted()) result.complete = false;
    std::ranges::stable_sort(result.hits, {}, &Detection::offset);
    return result;
}

bool extension_matches(const Detection& detection, std::string_view extension) {
    return std::ranges::find(detection.extensions, normalized_extension(extension)) != detection.extensions.end();
}

std::vector<EntropyPoint> entropy(
    const ByteSource& source, Range range, EntropyOptions options, std::stop_token stop) {
    check_range(source, range);
    check_stop(stop);
    require(options.window_bytes > 0 && options.step_bytes > 0,
        ErrorCode::invalid_argument, "Entropy window and step must be positive");
    const Offset point_count = range.length == 0 ? 0 : 1 + (range.length - 1) / options.step_bytes;
    std::vector<EntropyPoint> result;
    result.reserve(sized(point_count, options.max_points));
    std::array<Offset, 256> histogram{};
    Offset previous_start = range.offset;
    Offset previous_end = range.offset;
    for (Offset i = 0; i < point_count; ++i) {
        check_stop(stop);
        const auto start = range.offset + i * options.step_bytes;
        const auto length = std::min<Offset>(options.window_bytes, range.length - (start - range.offset));
        const auto end = start + length;
        if (start >= previous_end) {
            histogram.fill(0);
            previous_end = start;
        } else {
            visit_blocks(source, {previous_start, start - previous_start}, stop, [&](auto bytes) {
                for (auto byte : bytes) --histogram[byte];
            });
        }
        visit_blocks(source, {previous_end, end - previous_end}, stop, [&](auto bytes) {
            for (auto byte : bytes) ++histogram[byte];
        });
        double bits = 0;
        for (const auto count : histogram) {
            if (count == 0) continue;
            const auto p = static_cast<double>(count) / static_cast<double>(length);
            bits -= p * std::log2(p);
        }
        result.push_back({{start, length}, bits});
        previous_start = start;
        previous_end = end;
    }
    return result;
}

StringResult find_ascii_strings(const ByteSource& source, Range range, StringOptions options, std::stop_token stop) {
    check_range(source, range);
    check_stop(stop);
    require(options.min_length > 0, ErrorCode::invalid_argument, "Minimum string length must be positive");
    StringResult result;
    Bytes buffer(static_cast<std::size_t>(std::min<Offset>(block_size, range.length)));
    StringHit current;
    const auto flush = [&] {
        if (current.bytes.length >= options.min_length) {
            if (result.hits.size() == options.max_hits) {
                result.complete = false;
                return;
            }
            result.hits.push_back(std::move(current));
        }
        current = {};
    };
    for (Offset scanned = 0; scanned < range.length && result.complete;) {
        check_stop(stop);
        const auto size = static_cast<std::size_t>(std::min<Offset>(buffer.size(), range.length - scanned));
        const auto block = std::span(buffer).first(size);
        const auto start = range.offset + scanned;
        source.read(start, block);
        for (std::size_t i = 0; i < block.size(); ++i) {
            const auto value = block[i];
            if (value < 0x20 || value > 0x7e) {
                if (current.bytes.length != 0) flush();
                if (!result.complete) break;
                continue;
            }
            if (current.bytes.length == 0) current.bytes.offset = start + i;
            ++current.bytes.length;
            if (current.preview.size() < options.max_preview_bytes) {
                current.preview.push_back(static_cast<char>(value));
            }
        }
        scanned += size;
    }
    if (result.complete && current.bytes.length != 0) flush();
    return result;
}

} // namespace cybinarylab
