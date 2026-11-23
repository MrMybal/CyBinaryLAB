#include <cybinarylab/assessment.hpp>
#include <cybinarylab/scan.hpp>

#include "detail.hpp"

#include <cmath>
#include <string_view>

namespace cybinarylab {
namespace {

using namespace detail;

struct Capability {
    const char* code;
    const char* label;
    double score;
    std::initializer_list<std::string_view> names;
};

// Matched case-insensitively, without the A/W/Ex suffixes.
const Capability capabilities[]{
    {"imports-injection", "Process injection", 0.8,
        {"virtualallocex", "writeprocessmemory", "createremotethread", "ntunmapviewofsection", "zwunmapviewofsection",
            "queueuserapc", "setthreadcontext", "ntcreatethreadex", "rtlcreateuserthread", "openprocess"}},
    {"imports-anti-debug", "Anti-debugging", 0.5,
        {"isdebuggerpresent", "checkremotedebuggerpresent", "ntqueryinformationprocess", "outputdebugstring",
            "ptrace"}},
    {"imports-keylogging", "Keyboard capture", 0.7, {"setwindowshook", "getasynckeystate", "getkeyboardstate"}},
    {"imports-network", "Network access", 0.4,
        {"internetopen", "internetopenurl", "internetreadfile", "urldownloadtofile", "httpsendrequest", "wsastartup",
            "connect", "winhttpopen", "socket", "getaddrinfo"}},
    {"imports-execution", "Command execution", 0.4,
        {"winexec", "shellexecute", "createprocess", "system", "execve", "popen", "createprocessasuser"}},
    {"imports-persistence", "Persistence", 0.5,
        {"regsetvalue", "regcreatekey", "createservice", "changeserviceconfig", "startservicectrldispatcher"}},
    {"imports-crypto", "Encryption", 0.3,
        {"cryptencrypt", "cryptdecrypt", "cryptacquirecontext", "bcryptencrypt", "bcryptdecrypt"}},
    {"imports-dynamic", "Dynamic loading", 0.3, {"loadlibrary", "getprocaddress", "dlopen", "dlsym", "ldrloaddll"}},
};

const std::string_view packer_names[]{"upx0", "upx1", "upx2", ".aspack", ".adata", ".mpress1", ".mpress2", ".petite",
    ".themida", ".vmp0", ".vmp1", ".enigma1", ".enigma2", ".nsp0", ".nsp1", "pec1", "pec2", ".packed", ".rlpack",
    ".yp", ".perplex", "kkrunchy", ".winlice"};

std::string lowered(std::string_view text) {
    std::string out(text);
    for (auto& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string base_name(std::string_view name) {
    auto out = lowered(name);
    if (out.starts_with("_")) out.erase(0, 1);
    if (const auto at = out.find('@'); at != std::string::npos) out.resize(at);
    for (const std::string_view suffix : {"exw", "exa", "ex", "w", "a"}) {
        if (out.size() > suffix.size() + 3 && out.ends_with(suffix)) {
            out.resize(out.size() - suffix.size());
            break;
        }
    }
    return out;
}

bool writable(ExecutableFormat format, std::uint64_t flags) {
    switch (format) {
    case ExecutableFormat::pe: return (flags & 0x80000000u) != 0; // IMAGE_SCN_MEM_WRITE
    case ExecutableFormat::elf: return (flags & 0x1u) != 0;       // SHF_WRITE
    case ExecutableFormat::macho: return false;                   // Protections live on segments.
    }
    return false;
}

double entropy_of(const ByteSource& source, Range range, std::stop_token stop) {
    std::array<Offset, 256> histogram{};
    const auto length = std::min<Offset>(range.length, 16ull << 20);
    visit_blocks(source, {range.offset, length}, stop, [&](auto bytes) {
        for (const auto byte : bytes) ++histogram[byte];
    });
    double bits = 0;
    for (const auto count : histogram) {
        if (count == 0) continue;
        const auto p = static_cast<double>(count) / static_cast<double>(length);
        bits -= p * std::log2(p);
    }
    return bits;
}

} // namespace

std::vector<Finding> assess_executable(const ByteSource& source, const ExecutableInfo& executable, std::stop_token stop) {
    std::vector<Finding> findings;
    for (const auto& image : executable.images) {
        check_stop(stop);
        const auto prefix = executable.images.size() > 1 ? image.architecture + ": " : std::string{};
        bool entry_in_code = false;
        std::size_t executable_sections = 0;
        for (const auto& section : image.sections) {
            check_stop(stop);
            const auto name = section.name.empty() ? std::string("(unnamed)") : section.name;
            if (section.executable) ++executable_sections;
            if (section.executable && writable(executable.format, section.flags)) {
                findings.push_back({FindingKind::observation, "wx-section",
                    prefix + "Section " + name + " is both writable and executable.", section.file_bytes, 0.6});
            }
            const auto lower = lowered(section.name);
            if (std::ranges::find(packer_names, std::string_view(lower)) != std::end(packer_names)) {
                findings.push_back({FindingKind::observation, "packer-name",
                    prefix + "Section " + name + " carries the name of a known packer.", section.file_bytes, 0.7});
            }
            if (section.file_bytes && section.file_bytes->length >= 512
                && source.extent().contains(*section.file_bytes)) {
                const auto bits = entropy_of(source, *section.file_bytes, stop);
                if (bits >= 7.2) {
                    char value[16];
                    std::snprintf(value, sizeof(value), "%.2f", bits);
                    findings.push_back({FindingKind::statistical_signal, "packed-section",
                        prefix + "Section " + name + " has an entropy of " + value
                            + " bits per byte: packed, compressed or encrypted content.",
                        section.file_bytes, bits >= 7.6 ? 0.7 : 0.5});
                }
            }
            if (section.executable && section.virtual_range && (!section.file_bytes || section.file_bytes->length == 0)
                && section.virtual_range->length >= 4096) {
                findings.push_back({FindingKind::observation, "empty-code-section",
                    prefix + "Executable section " + name + " has no bytes in the file but occupies memory: "
                        "code written at run time, typical of unpackers.", std::nullopt, 0.6});
            }
            if (image.entry_point && section.virtual_range && section.executable
                && section.virtual_range->contains({*image.entry_point, 1})) {
                entry_in_code = true;
            }
        }
        if (image.entry_point && executable_sections != 0 && !entry_in_code) {
            findings.push_back({FindingKind::observation, "entry-outside-code",
                prefix + "The entry point is outside every executable section.", std::nullopt, 0.6});
        }
        if (executable.format == ExecutableFormat::pe && !image.imports.empty() && image.imports.size() < 6) {
            findings.push_back({FindingKind::observation, "few-imports",
                prefix + "Only " + std::to_string(image.imports.size())
                    + " imports: the real ones may be resolved at run time by a packer or loader.",
                std::nullopt, 0.4});
        }
        std::vector<std::string> names;
        // Both the exact name (VirtualAllocEx) and the name without A/W/Ex (CreateProcessW).
        const auto add = [&](const std::string& name) {
            names.push_back(lowered(name));
            names.push_back(base_name(name));
        };
        for (const auto& entry : image.imports) add(entry.name);
        for (const auto& symbol : image.symbols) {
            if (!symbol.defined && symbol.table == SymbolTable::dynamic_table) add(symbol.name);
        }
        for (const auto& capability : capabilities) {
            std::string list;
            std::size_t found = 0;
            for (const auto& wanted : capability.names) {
                if (std::ranges::find(names, wanted) == names.end()) continue;
                ++found;
                if (found <= 6) list += (list.empty() ? "" : ", ") + std::string(wanted);
            }
            if (found == 0) continue;
            // Dynamic loading alone is common; it matters with few imports.
            if (std::string_view(capability.code) == "imports-dynamic" && image.imports.size() >= 20) continue;
            findings.push_back({FindingKind::observation, capability.code,
                prefix + capability.label + ": " + list + ".", std::nullopt,
                std::min(1.0, capability.score + 0.05 * static_cast<double>(found - 1))});
        }
    }
    std::ranges::stable_sort(findings, [](const Finding& a, const Finding& b) { return a.score > b.score; });
    return findings;
}

} // namespace cybinarylab
