#include "detail.hpp"

#include <cstdio>

namespace cybinarylab::ui {
namespace {

using namespace detail;

const char* verification(Verification value) {
    switch (value) {
    case Verification::signature: return "Signature only";
    case Verification::structure: return "Validated structure";
    case Verification::incomplete: return "Incomplete";
    case Verification::unsupported: return "Unsupported";
    case Verification::invalid: return "Invalid";
    case Verification::limit_reached: return "Limit reached";
    }
    return "Unknown";
}

const char* fragment_format(FragmentFormat value) {
    switch (value) {
    case FragmentFormat::png: return "PNG";
    case FragmentFormat::zip: return "ZIP";
    case FragmentFormat::bmp: return "BMP";
    case FragmentFormat::wav: return "WAV";
    }
    return "?";
}

void annotation_node(const HexAnnotation& entry, std::optional<Range>& clicked) {
    const cyui::ScopedID scope(&entry);
    const auto flags = entry.children.empty() && entry.source_extents.empty()
        ? ImGuiTreeNodeFlags_Leaf : ImGuiTreeNodeFlags_OpenOnArrow;
    const bool opened = ImGui::TreeNodeEx("entry", flags, "%s  %s", entry.label.c_str(), range_text(entry.bytes).c_str());
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) clicked = entry.bytes;
    if (!opened) return;
    for (const auto& extent : entry.source_extents) {
        cyui::textDim("%s %s", message("Physical range").c_str(), range_text(extent.physical).c_str());
    }
    for (const auto& child : entry.children) annotation_node(child, clicked);
    ImGui::TreePop();
}

void display_steganalysis(const SteganalysisReport& report) {
    if (!cyui::beginProperties("bit statistics")) return;
    cyui::property(message("Channel").c_str());
    text(report.channel);
    cyui::property(message("Bit").c_str());
    text(std::to_string(report.bit));
    cyui::property(message("Zeros / ones").c_str());
    text(std::to_string(report.bits.zeros) + " / " + std::to_string(report.bits.ones));
    cyui::property(message("Transitions").c_str());
    text(std::to_string(report.bits.transitions));
    cyui::property(message("Bit entropy").c_str());
    ImGui::Text("%.5f", report.bits.entropy);
    cyui::property(message("Pair chi-square / pairs").c_str());
    ImGui::Text("%.5f / %zu", report.bits.pair_chi_square, report.bits.chi_square_pairs);
    if (report.rs) {
        const auto& rs = *report.rs;
        cyui::property(message("RS groups").c_str());
        text(std::to_string(rs.groups));
        cyui::property(message("RS regular / singular").c_str());
        text(std::to_string(rs.regular) + " / " + std::to_string(rs.singular));
        cyui::property(message("RS inverse regular / singular").c_str());
        text(std::to_string(rs.inverse_regular) + " / " + std::to_string(rs.inverse_singular));
    }
    cyui::endProperties();
}

} // namespace

std::optional<Range> draw_disassembly_view(const char* id, const DisassemblyResult& result) {
    const cyui::ScopedID scope(id);
    std::optional<Range> clicked;
    const auto& list = result.instructions;
    if (list.empty()) dim("No decoded instructions.");
    else {
        const cyui::ScopedFont mono(cyui::monoFont());
        const Table table("instructions", {"Offset", "Virtual address", "Bytes", "Instruction"}, list.size());
        table.rows(list.size(), [&](std::size_t index) {
            const auto& instruction = list[index];
            if (ImGui::TableSetColumnIndex(0)
                && ImGui::Selectable((hex(instruction.file_bytes.offset) + "##instruction").c_str())) {
                clicked = instruction.file_bytes;
            }
            column(1, address(instruction.virtual_address));
            std::string bytes;
            for (const auto byte : instruction.bytes) {
                char pair[3]{};
                std::snprintf(pair, sizeof(pair), "%02X", static_cast<unsigned>(byte));
                if (!bytes.empty()) bytes.push_back(' ');
                bytes += pair;
            }
            column(2, bytes);
            column(3, instruction.operands.empty() ? instruction.mnemonic
                : instruction.mnemonic + " " + instruction.operands);
        });
    }
    if (result.reason != DisassemblyStop::complete) {
        const auto* reason = result.reason == DisassemblyStop::undecodable ? "Undecodable byte"
            : result.reason == DisassemblyStop::byte_limit ? "Byte limit" : "Instruction limit";
        cyui::textDim("%s  %s", message(reason).c_str(), address(result.next_offset).c_str());
    }
    return clicked;
}

std::optional<Range> draw_diff_view(const char* id, const DiffResult& result) {
    const cyui::ScopedID scope(id);
    std::optional<Range> clicked;
    if (result.hunks.empty()) dim("No differences in the result.");
    else {
        const Table table("hunks", {"Change", "Primary range", "Comparison range"}, result.hunks.size());
        table.rows(result.hunks.size(), [&](std::size_t index) {
            const auto& hunk = result.hunks[index];
            const auto* kind = hunk.kind == DiffKind::insertion ? "Insertion"
                : hunk.kind == DiffKind::deletion ? "Deletion" : "Replacement";
            column(0, message(kind));
            if (ImGui::TableSetColumnIndex(1) && range_link(hunk.left)) clicked = hunk.left;
            column(2, range_text(hunk.right));
        });
    }
    if (!result.complete) notice("The result reached a configured limit.");
    return clicked;
}

namespace detail {

std::optional<Range> search_results(const HexSearchResult& result) {
    std::optional<Range> clicked;
    if (result.hits.empty()) dim("No matches.");
    else {
        const Table table("hits", {"Matches"}, result.hits.size());
        table.rows(result.hits.size(), [&](std::size_t index) {
            if (ImGui::TableSetColumnIndex(0) && range_link(result.hits[index])) clicked = result.hits[index];
        });
    }
    if (!result.complete) notice("The result reached a configured limit.");
    return clicked;
}

} // namespace detail

std::optional<Range> draw_artifacts_view(const char* id, const WorkspaceData& data) {
    const cyui::ScopedID scope(id);
    std::optional<Range> clicked;
    if (data.signatures) {
        const auto& report = *data.signatures;
        if (report.hits.empty()) dim("No file signatures found.");
        else {
            const Table table("signatures", {"Format", "Range", "Verification", "Detail"}, report.hits.size());
            table.rows(report.hits.size(), [&](std::size_t index) {
                const auto& hit = report.hits[index];
                column(0, hit.format);
                const auto range = hit.bytes.value_or(hit.signature);
                if (ImGui::TableSetColumnIndex(1) && range_link(range)) clicked = range;
                column(2, message(verification(hit.verification)));
                column(3, hit.detail);
            });
        }
        if (!report.complete) notice("The result reached a configured limit.");
    }
    if (!data.annotations.empty() && cyui::beginSection(label("Annotations").c_str(), true)) {
        for (const auto& annotation : data.annotations) annotation_node(annotation, clicked);
        cyui::endSection();
    }
    if (data.fragments && cyui::beginSection(label("Fragment recoveries").c_str())) {
        const auto& report = *data.fragments;
        if (report.recoveries.empty()) dim("No fragment recoveries.");
        for (const auto& recovery : report.recoveries) {
            const cyui::ScopedID item(&recovery);
            const auto title = std::string(fragment_format(recovery.format)) + "  " + std::to_string(recovery.size);
            if (!ImGui::TreeNodeEx("recovery", ImGuiTreeNodeFlags_None, "%s", title.c_str())) continue;
            dim(recovery.verification == FragmentVerification::checksums ? "Checksums validated" : "Validated structure");
            text(recovery.sha256);
            {
                const Table table("fragments", {"Logical range", "Physical range"}, recovery.extents.size());
                table.rows(recovery.extents.size(), [&](std::size_t index) {
                    const auto& extent = recovery.extents[index];
                    column(0, range_text(extent.logical));
                    if (ImGui::TableSetColumnIndex(1) && range_link(extent.physical)) clicked = extent.physical;
                });
            }
            ImGui::TreePop();
        }
        if (!report.complete) notice("The result reached a configured limit.");
        cyui::endSection();
    }
    return clicked;
}

std::optional<Range> draw_triage_view(const char* id, const WorkspaceData& data) {
    const cyui::ScopedID scope(id);
    std::optional<Range> clicked;
    if (data.entropy && cyui::beginSection(label("Entropy").c_str(), true)) {
        const auto& points = *data.entropy;
        if (points.empty()) dim("No entropy windows.");
        else {
            const Table table("entropy", {"Range", "Bits per byte"}, points.size());
            table.rows(points.size(), [&](std::size_t index) {
                const auto& point = points[index];
                if (ImGui::TableSetColumnIndex(0) && range_link(point.bytes)) clicked = point.bytes;
                if (ImGui::TableSetColumnIndex(1)) ImGui::Text("%.5f", point.bits_per_byte);
            });
        }
        cyui::endSection();
    }
    if (data.strings && cyui::beginSection(label("Strings").c_str(), true)) {
        const auto& report = *data.strings;
        if (report.hits.empty()) dim("No strings found.");
        else {
            const Table table("strings", {"Range", "Preview"}, report.hits.size());
            table.rows(report.hits.size(), [&](std::size_t index) {
                const auto& hit = report.hits[index];
                if (ImGui::TableSetColumnIndex(0) && range_link(hit.bytes)) clicked = hit.bytes;
                column(1, hit.preview);
            });
        }
        if (!report.complete) notice("The result reached a configured limit.");
        cyui::endSection();
    }
    if (data.steganalysis && cyui::beginSection(label("Steganalysis").c_str(), true)) {
        display_steganalysis(*data.steganalysis);
        cyui::endSection();
    }
    return clicked;
}

namespace detail {

std::optional<Range> sections(const ExecutableImage& image, std::size_t& section_index) {
    std::optional<Range> clicked;
    if (image.sections.empty()) {
        dim("No sections.");
        return clicked;
    }
    const Table table("sections", {"Section", "Segment", "File range", "Virtual range", "Executable"}, image.sections.size());
    table.rows(image.sections.size(), [&](std::size_t index) {
        const auto& section = image.sections[index];
        if (ImGui::TableSetColumnIndex(0)
            && ImGui::Selectable(((section.name.empty() ? message("Unnamed section") : section.name) + "###section").c_str(),
                section_index == index)) section_index = index;
        column(1, section.segment);
        if (ImGui::TableSetColumnIndex(2)) {
            if (!section.file_bytes) text("—");
            else if (range_link(*section.file_bytes)) clicked = section.file_bytes;
        }
        column(3, section.virtual_range ? range_text(*section.virtual_range) : "—");
        column(4, section.executable ? message("Yes") : "—");
    });
    return clicked;
}

void imports(const ExecutableImage& image) {
    if (image.imports.empty()) {
        dim("No imports.");
        return;
    }
    const Table table("imports", {"Import", "Library", "Version", "Slot address"}, image.imports.size());
    table.rows(image.imports.size(), [&](std::size_t index) {
        const auto& entry = image.imports[index];
        column(0, entry.ordinal ? "#" + std::to_string(*entry.ordinal) : entry.name);
        column(1, entry.library);
        column(2, entry.version);
        column(3, address(entry.slot_address));
    });
}

std::optional<Range> symbols(const ExecutableImage& image) {
    std::optional<Range> clicked;
    if (image.symbols.empty()) {
        dim("No symbols.");
        return clicked;
    }
    const Table table("symbols", {"Symbol", "Table", "Virtual address", "Raw value", "Size"}, image.symbols.size());
    table.rows(image.symbols.size(), [&](std::size_t index) {
        const auto& symbol = image.symbols[index];
        const auto* kind = symbol.table == SymbolTable::static_table ? "Static"
            : symbol.table == SymbolTable::dynamic_table ? "Dynamic" : "Export";
        column(0, symbol.name);
        column(1, message(kind));
        if (ImGui::TableSetColumnIndex(2)) {
            if (!symbol.virtual_address) text("—");
            else if (ImGui::Selectable((hex(*symbol.virtual_address) + "##address").c_str())) {
                const auto offsets = va_to_file_offset(image, *symbol.virtual_address);
                if (offsets.size() == 1) clicked = Range{offsets.front(), 1};
            }
        }
        column(3, hex(symbol.raw_value));
        column(4, symbol.size ? std::to_string(*symbol.size) : "—");
    });
    return clicked;
}

} // namespace detail
} // namespace cybinarylab::ui
