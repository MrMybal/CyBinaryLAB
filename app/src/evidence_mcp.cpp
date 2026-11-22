#include "evidence_mcp.hpp"

#include <cybinarylab/cybinarylab.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <limits>

namespace cybinarylab::app {
namespace {

using namespace cybinarylab;
using cymcp::CallContext;
using cymcp::Json;

constexpr Offset scan_limit = 16ull << 20;
constexpr Offset image_limit = 32ull << 20;

// Make the transport's cancellation visible even within long ByteSource operations.
class CheckedSource final : public ByteSource {
public:
    CheckedSource(const ByteSource& source, const cymcp::Cancellation& cancellation)
        : source_(source), cancellation_(cancellation) {}

    Offset size() const noexcept override { return source_.size(); }
    void read(Offset offset, std::span<std::uint8_t> destination) const override {
        cancellation_.check();
        source_.read(offset, destination);
    }

private:
    const ByteSource& source_;
    const cymcp::Cancellation& cancellation_;
};

const ByteSource& lookup(const std::vector<McpEvidence>& files, const Json& id) {
    const auto& name = id.get_ref<const std::string&>();
    const auto found = std::ranges::find(files, name, &McpEvidence::id);
    if (found == files.end()) throw cymcp::Error("EvidenceNotFound", "Use an ID from list_evidence");
    return *found->source;
}

Range select(const ByteSource& source, const Json& args, Offset limit,
    const char* offset_key = "offset", const char* length_key = "length", bool partial_default = true) {
    const auto offset = args.value(offset_key, Offset{});
    if (offset > source.size()) throw cymcp::Error("InvalidRange", "Offset exceeds evidence size");
    const auto tail = source.size() - offset;
    const auto length = args.value(length_key, partial_default ? std::min(tail, limit) : tail);
    if (length > tail) throw cymcp::Error("InvalidRange", "Range exceeds evidence size");
    if (length > limit) throw cymcp::Error("RangeLimit", "Specify a shorter range in length");
    return {offset, length};
}

Json range_json(Range range) { return {{"offset", range.offset}, {"length", range.length}}; }

Json result_range(const ByteSource& source, Range range) {
    const auto end = range.offset + range.length;
    return {{"range", range_json(range)}, {"next_offset", end < source.size() ? Json(end) : Json(nullptr)}};
}

Json address(std::optional<Offset> value) {
    if (!value) return nullptr;
    std::array<char, 16> text{};
    const auto ptr = std::to_chars(text.data(), text.data() + text.size(), *value, 16).ptr;
    return "0x" + std::string(text.data(), ptr);
}

std::string hex(std::span<const std::uint8_t> bytes) {
    constexpr std::string_view digits = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (const auto byte : bytes) {
        out.push_back(digits[byte >> 4]);
        out.push_back(digits[byte & 15]);
    }
    return out;
}

const char* verification(Verification value) {
    switch (value) {
    case Verification::signature: return "signature";
    case Verification::structure: return "structure";
    case Verification::incomplete: return "incomplete";
    case Verification::unsupported: return "unsupported";
    case Verification::invalid: return "invalid";
    case Verification::limit_reached: return "limit_reached";
    }
    return "unknown";
}

Json executable_json(const ExecutableInfo& executable) {
    Json images = Json::array();
    for (const auto& image : executable.images) {
        Json sections = Json::array(), imports = Json::array(), symbols = Json::array();
        constexpr std::size_t preview_count = 128;
        for (std::size_t i = 0; i < std::min(image.sections.size(), preview_count); ++i) {
            const auto& section = image.sections[i];
            sections.push_back({{"index", i}, {"name", section.name.substr(0, 256)}, {"segment", section.segment.substr(0, 256)},
                {"executable", section.executable}, {"file_range", section.file_bytes ? range_json(*section.file_bytes) : Json(nullptr)},
                {"virtual_address", address(section.virtual_range ? std::optional(section.virtual_range->offset) : std::nullopt)},
                {"virtual_size", section.virtual_range ? Json(section.virtual_range->length) : Json(nullptr)}});
        }
        for (std::size_t i = 0; i < std::min(image.imports.size(), preview_count); ++i) {
            const auto& entry = image.imports[i];
            imports.push_back({{"name", entry.name.substr(0, 256)}, {"library", entry.library.substr(0, 256)}, {"slot", address(entry.slot_address)},
                {"ordinal", entry.ordinal ? Json(*entry.ordinal) : Json(nullptr)}});
        }
        for (std::size_t i = 0; i < std::min(image.symbols.size(), preview_count); ++i) {
            const auto& entry = image.symbols[i];
            symbols.push_back({{"name", entry.name.substr(0, 256)}, {"address", address(entry.virtual_address)}, {"defined", entry.defined}});
        }
        images.push_back({{"range", range_json(image.bytes)}, {"architecture", image.architecture}, {"bits", image.bits},
            {"entry_point", address(image.entry_point)}, {"section_count", image.sections.size()},
            {"import_count", image.imports.size()}, {"symbol_count", image.symbols.size()},
            {"sections", std::move(sections)}, {"imports", std::move(imports)}, {"symbols", std::move(symbols)}});
    }
    const auto format = executable.format == ExecutableFormat::pe ? "PE" : executable.format == ExecutableFormat::elf ? "ELF" : "Mach-O";
    return {{"format", format}, {"universal", executable.universal}, {"images", std::move(images)}};
}

Json integer(Offset max = std::numeric_limits<Offset>::max()) {
    return {{"type", "integer"}, {"minimum", 0}, {"maximum", max}};
}

Json string(std::size_t length) { return {{"type", "string"}, {"minLength", 1}, {"maxLength", length}}; }

Json range_properties(Offset limit) { return {{"evidence", string(32)}, {"offset", integer()}, {"length", integer(limit)}}; }

void add(cymcp::Registry& registry, std::string name, std::string description, Json properties,
    Json required, std::function<Json(const Json&, const CallContext&)> handler) {
    registry.add({std::move(name), std::move(description),
        {{"type", "object"}, {"properties", std::move(properties)}, {"required", std::move(required)}, {"additionalProperties", false}},
        {{"type", "object"}}, true,
        [handler = std::move(handler)](const Json& args, const CallContext& context) {
            try {
                context.cancellation.check();
                auto result = handler(args, context);
                context.cancellation.check();
                // Executable names and file labels may contain malformed UTF-8.
                return Json::parse(result.dump(-1, ' ', false, Json::error_handler_t::replace));
            } catch (const Error& error) {
                throw cymcp::Error("AnalysisError", error.what());
            }
        }, {}});
}

void register_tools(cymcp::Registry& registry, std::shared_ptr<const std::vector<McpEvidence>> files) {
    const auto source = [files](const Json& args, const CallContext& context) {
        return CheckedSource(lookup(*files, args.at("evidence")), context.cancellation);
    };
    add(registry, "list_evidence", "List the evidence files authorized at server startup and their opaque IDs",
        Json::object(), Json::array(), [files](const Json&, const CallContext&) {
            Json evidence = Json::array();
            for (const auto& file : *files) {
                evidence.push_back({{"id", file.id}, {"name", file.name}, {"size", file.source->size()}});
            }
            return Json{{"evidence", std::move(evidence)}, {"lief", lief_available()}, {"capstone", capstone_available()}};
        });
    add(registry, "read_bytes", "Read up to 4096 evidence bytes as hexadecimal at an explicit offset and length",
        range_properties(4096), {"evidence", "offset", "length"}, [source](const Json& args, const CallContext& context) {
            const auto input = source(args, context);
            const auto range = select(input, args, 4096);
            return Json{{"range", range_json(range)}, {"hex", hex(read_bytes(input, range, 4096))}};
        });
    add(registry, "sha256_range", "Hash an evidence range of up to 16 MiB using SHA-256",
        range_properties(scan_limit), {"evidence", "offset", "length"}, [source](const Json& args, const CallContext& context) {
            const auto input = source(args, context);
            const auto range = select(input, args, scan_limit);
            return Json{{"range", range_json(range)}, {"sha256", sha256(input, range)}};
        });
    add(registry, "scan_signatures", "Find file signatures and contiguous carving candidates in a window up to 16 MiB",
        range_properties(scan_limit), {"evidence"}, [source](const Json& args, const CallContext& context) {
            const auto input = source(args, context);
            const auto range = select(input, args, scan_limit);
            const auto report = SignatureScanner{}.scan(input, range,
                {.parse = {.max_validation_bytes = scan_limit}, .max_candidates = 4096, .max_hits = 128, .include_unverified = true});
            auto out = result_range(input, range);
            out["complete"] = report.complete;
            out["hits"] = Json::array();
            for (const auto& hit : report.hits) {
                out["hits"].push_back({{"format", hit.format}, {"offset", hit.offset}, {"verification", verification(hit.verification)},
                    {"signature", range_json(hit.signature)}, {"artifact", hit.bytes ? range_json(*hit.bytes) : Json(nullptr)}});
            }
            return out;
        });
    auto search = range_properties(scan_limit);
    search["pattern"] = string(512);
    add(registry, "search_hex", "Find hexadecimal patterns with ?? and nibble wildcards in a window up to 16 MiB",
        std::move(search), {"evidence", "pattern"}, [source](const Json& args, const CallContext& context) {
            const auto input = source(args, context);
            const auto range = select(input, args, scan_limit);
            const auto result = find_hex(input, range, parse_hex_pattern(args.at("pattern").get<std::string>()), {.max_hits = 256});
            auto out = result_range(input, range);
            out["complete"] = result.complete;
            out["hits"] = Json::array();
            for (const auto hit : result.hits) out["hits"].push_back(range_json(hit));
            return out;
        });
    add(registry, "triage", "Measure entropy and locate printable ASCII strings in a window up to 16 MiB",
        range_properties(scan_limit), {"evidence"}, [source](const Json& args, const CallContext& context) {
            const auto input = source(args, context);
            const auto range = select(input, args, scan_limit);
            const auto step = std::max<std::size_t>(4096, static_cast<std::size_t>(range.length / 256 + 1));
            const auto points = entropy(input, range, {.step_bytes = step, .max_points = 256});
            const auto strings = find_ascii_strings(input, range, {.max_preview_bytes = 160, .max_hits = 128});
            auto out = result_range(input, range);
            out["entropy"] = Json::array();
            out["strings"] = Json::array();
            out["strings_complete"] = strings.complete;
            for (const auto& point : points) out["entropy"].push_back({{"range", range_json(point.bytes)}, {"bits_per_byte", point.bits_per_byte}});
            for (const auto& hit : strings.hits) out["strings"].push_back({{"range", range_json(hit.bytes)}, {"preview", hit.preview}});
            return out;
        });
    add(registry, "compare", "Compare two authorized evidence ranges of up to 16 MiB each",
        {{"left", string(32)}, {"right", string(32)}, {"left_offset", integer()}, {"right_offset", integer()},
         {"left_length", integer(scan_limit)}, {"right_length", integer(scan_limit)}}, {"left", "right"},
        [files](const Json& args, const CallContext& context) {
            const CheckedSource left(lookup(*files, args.at("left")), context.cancellation);
            const CheckedSource right(lookup(*files, args.at("right")), context.cancellation);
            const auto a = select(left, args, scan_limit, "left_offset", "left_length");
            const auto b = select(right, args, scan_limit, "right_offset", "right_length");
            const auto report = diff_bytes(left, a, right, b, {.max_hunks = 128, .lookahead_bytes = 4096});
            Json hunks = Json::array();
            for (const auto& hunk : report.hunks) {
                const auto kind = hunk.kind == DiffKind::replacement ? "replacement" : hunk.kind == DiffKind::insertion ? "insertion" : "deletion";
                hunks.push_back({{"kind", kind}, {"left", range_json(hunk.left)}, {"right", range_json(hunk.right)}});
            }
            return Json{{"left", result_range(left, a)}, {"right", result_range(right, b)},
                {"complete", report.complete}, {"hunks", std::move(hunks)}};
        });

    if (!lief_available()) return;
    const auto inspect = [](const ByteSource& input, const Json& args) {
        return inspect_executable(input, select(input, args, image_limit, "offset", "length", false),
            {.max_input_bytes = image_limit, .max_images = 8, .max_records = 32'768});
    };
    add(registry, "inspect_executable", "Describe PE, ELF or Mach-O headers and preview sections, imports and symbols in a complete image up to 32 MiB",
        range_properties(image_limit), {"evidence"}, [source, inspect](const Json& args, const CallContext& context) {
            return executable_json(inspect(source(args, context), args));
        });
    if (!capstone_available()) return;
    auto disassemble = range_properties(image_limit);
    disassemble["image"] = integer(7);
    disassemble["section"] = integer(32'767);
    disassemble["start_offset"] = integer();
    disassemble["arm_mode"] = {{"type", "string"}, {"enum", {"auto", "arm", "thumb"}}};
    add(registry, "disassemble_section", "Decode a page of instructions from a file-backed executable section selected by index",
        std::move(disassemble), {"evidence", "image", "section"}, [source, inspect](const Json& args, const CallContext& context) {
            const auto input = source(args, context);
            const auto info = inspect(input, args);
            const auto image = args.at("image").get<std::size_t>();
            const auto section = args.at("section").get<std::size_t>();
            if (image >= info.images.size() || section >= info.images[image].sections.size()) {
                throw cymcp::Error("InvalidSection", "Use image and section indices from inspect_executable");
            }
            const auto mode = args.value("arm_mode", std::string("auto"));
            DisassemblyOptions options{.max_bytes = 32 * 1024, .max_instructions = 128,
                .arm_mode = mode == "arm" ? ArmMode::arm : mode == "thumb" ? ArmMode::thumb : ArmMode::automatic};
            const auto& target = info.images[image].sections[section];
            if (args.contains("start_offset") && target.file_bytes) {
                auto range = *target.file_bytes;
                if (target.virtual_range) range.length = std::min(range.length, target.virtual_range->length);
                const auto offset = args.at("start_offset").get<Offset>();
                if (!range.contains({offset, 1})) throw cymcp::Error("InvalidRange", "Start offset is outside the code section");
                options.range = Range{offset, range.length - (offset - range.offset)};
            }
            const auto result = disassemble_section(input, info, image, section, options);
            Json instructions = Json::array();
            for (const auto& op : result.instructions) {
                instructions.push_back({{"range", range_json(op.file_bytes)}, {"virtual_address", address(op.virtual_address)},
                    {"bytes", hex(op.bytes)}, {"mnemonic", op.mnemonic}, {"operands", op.operands}});
            }
            const char* reason = "complete";
            if (result.reason == DisassemblyStop::byte_limit) reason = "byte_limit";
            if (result.reason == DisassemblyStop::instruction_limit) reason = "instruction_limit";
            if (result.reason == DisassemblyStop::undecodable) reason = "undecodable";
            return Json{{"range", range_json(result.bytes)}, {"instructions", std::move(instructions)}, {"reason", reason},
                {"next_offset", result.next_offset ? Json(*result.next_offset) : Json(nullptr)}};
        });
}

} // namespace

std::shared_ptr<cymcp::Registry> evidence_operations(std::vector<McpEvidence> files) {
    auto registry = std::make_shared<cymcp::Registry>(cymcp::Policy::allow_all());
    register_tools(*registry, std::make_shared<const std::vector<McpEvidence>>(std::move(files)));
    return registry;
}

} // namespace cybinarylab::app
