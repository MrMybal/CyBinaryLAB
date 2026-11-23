#include "detail.hpp"

#include <cmath>

namespace cybinarylab::ui {
namespace detail {

const char* verification_key(Verification value) {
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

cyui::Tone verification_tone(Verification value) {
    switch (value) {
    case Verification::structure: return cyui::Tone::success;
    case Verification::signature: return cyui::Tone::neutral;
    case Verification::incomplete:
    case Verification::limit_reached: return cyui::Tone::warning;
    case Verification::invalid: return cyui::Tone::error;
    case Verification::unsupported: return cyui::Tone::info;
    }
    return cyui::Tone::neutral;
}

const char* format_name(ExecutableFormat format) {
    switch (format) {
    case ExecutableFormat::pe: return "PE";
    case ExecutableFormat::elf: return "ELF";
    case ExecutableFormat::macho: return "Mach-O";
    }
    return "?";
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

bool file_code(const ExecutableSection& section) {
    return section.executable && section.file_bytes && section.file_bytes->length != 0;
}

std::optional<Range> entropy_chart(const char* id, const std::vector<EntropyPoint>& points, float height,
    std::optional<Range> selection, Offset size) {
    const cyui::ScopedID scope(id);
    std::optional<Range> clicked;
    const auto& p = cyui::palette();
    const auto width = ImGui::GetContentRegionAvail().x;
    if (points.empty() || width < cyui::dp(40.0f) || height < cyui::dp(40.0f)) return clicked;
    const auto origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##chart", ImVec2(width, height));
    const auto hovered = ImGui::IsItemHovered();
    auto* list = ImGui::GetWindowDrawList();
    const auto axis = ImGui::CalcTextSize("8").x + cyui::dp(8.0f);
    const ImVec2 min(origin.x + axis, origin.y + cyui::dp(4.0f));
    const ImVec2 max(origin.x + width, origin.y + height - cyui::dp(2.0f));
    const auto plot_width = std::max(1.0f, max.x - min.x);
    const auto plot_height = std::max(1.0f, max.y - min.y);
    list->AddRectFilled(min, max, p.bg0, cyui::dp(3.0f));
    const auto y_of = [&](double bits) { return max.y - plot_height * static_cast<float>(std::clamp(bits, 0.0, 8.0) / 8.0); };
    for (int level = 0; level <= 8; level += 2) {
        const auto y = y_of(level);
        list->AddLine(ImVec2(min.x, y), ImVec2(max.x, y), level == 0 || level == 8 ? p.gridStrong : p.grid);
        char text_level[4];
        std::snprintf(text_level, sizeof(text_level), "%d", level);
        list->AddText(ImVec2(origin.x, y - ImGui::GetTextLineHeight() * 0.5f), p.textFaint, text_level);
    }
    // High-entropy threshold: compressed or encrypted content usually lies above it.
    const auto threshold = y_of(7.5);
    for (float x = min.x; x < max.x; x += cyui::dp(8.0f)) {
        list->AddLine(ImVec2(x, threshold), ImVec2(std::min(max.x, x + cyui::dp(4.0f)), threshold),
            cyui::alpha(p.warning, 0.7f));
    }
    const auto first = points.front().bytes.offset;
    const auto last = points.back().bytes.offset + points.back().bytes.length;
    const auto span = static_cast<double>(std::max<Offset>(1, last - first));
    const auto x_of = [&](Offset offset) {
        return min.x + plot_width * static_cast<float>(static_cast<double>(offset - std::min(offset, first)) / span);
    };
    if (selection && size != 0) {
        const auto a = x_of(std::clamp(selection->offset, first, last));
        const auto b = x_of(std::clamp(selection->offset + selection->length, first, last));
        list->AddRectFilled(ImVec2(a, min.y), ImVec2(std::max(b, a + cyui::dp(2.0f)), max.y), p.selection);
    }
    // One column per pixel, keeping each column's maximum so short spikes stay visible.
    const auto columns = static_cast<std::size_t>(plot_width);
    std::vector<float> peak(columns, -1.0f);
    for (const auto& point : points) {
        const auto column = std::min(columns - 1, static_cast<std::size_t>(std::max(0.0f, x_of(point.bytes.offset) - min.x)));
        const auto end = std::min(columns - 1,
            static_cast<std::size_t>(std::max(0.0f, x_of(point.bytes.offset + point.bytes.length) - min.x)));
        for (auto c = column; c <= end; ++c) peak[c] = std::max(peak[c], static_cast<float>(point.bits_per_byte));
    }
    const auto fill = cyui::alpha(p.accent, 0.22f);
    ImVec2 previous{};
    bool has_previous = false;
    for (std::size_t c = 0; c < columns; ++c) {
        if (peak[c] < 0) {
            has_previous = false;
            continue;
        }
        const auto x = min.x + static_cast<float>(c);
        const ImVec2 point(x, y_of(peak[c]));
        list->AddLine(ImVec2(x, point.y), ImVec2(x, max.y), fill, 1.0f);
        if (has_previous) list->AddLine(previous, point, peak[c] >= 7.5f ? p.warning : p.accent, cyui::dp(1.5f));
        previous = point;
        has_previous = true;
    }
    if (hovered) {
        const auto mouse = ImGui::GetIO().MousePos;
        const auto t = std::clamp((mouse.x - min.x) / plot_width, 0.0f, 1.0f);
        const auto target = first + static_cast<Offset>(t * span);
        const auto it = std::ranges::lower_bound(points, target, {},
            [](const EntropyPoint& point) { return point.bytes.offset + point.bytes.length; });
        if (it != points.end()) {
            list->AddLine(ImVec2(mouse.x, min.y), ImVec2(mouse.x, max.y), p.textDim);
            char value[32];
            std::snprintf(value, sizeof(value), "%.3f", it->bits_per_byte);
            ImGui::SetTooltip("%s  %s\n%s %s", message("Offset").c_str(), hex(it->bytes.offset).c_str(), value,
                message("bits per byte").c_str());
            if (ImGui::IsItemClicked()) clicked = it->bytes;
        }
    }
    return clicked;
}

std::optional<Range> search_results(const HexSearchResult& result) {
    std::optional<Range> clicked;
    if (result.hits.empty()) dim("No matches.");
    else {
        const Table table("hits", {"Offset", "Length"}, -1.0f, 8);
        table.rows(result.hits.size(), [&](std::size_t index) {
            if (ImGui::TableSetColumnIndex(0) && range_link(result.hits[index])) clicked = result.hits[index];
            column(1, grouped(result.hits[index].length));
        });
    }
    if (!result.complete) notice("The result reached a configured limit.");
    return clicked;
}

std::optional<Range> sections(const ExecutableImage& image, std::size_t& section_index, bool& disassemble) {
    std::optional<Range> clicked;
    if (image.sections.empty()) {
        dim("No sections.");
        return clicked;
    }
    const Table table("sections", {"Section", "Segment", "File offset", "File size", "Virtual address", "Virtual size",
        "Flags"});
    table.rows(image.sections.size(), [&](std::size_t index) {
        const auto& section = image.sections[index];
        if (ImGui::TableSetColumnIndex(0)) {
            const auto name = section.name.empty() ? message("Unnamed section") : section.name;
            if (link_row((name + "###section").c_str(), section_index == index)) {
                section_index = index;
                if (section.file_bytes) clicked = section.file_bytes;
            }
        }
        column(1, section.segment);
        if (ImGui::TableSetColumnIndex(2)) {
            if (!section.file_bytes) cyui::textFaint("—");
            else text(hex(section.file_bytes->offset));
        }
        column(3, section.file_bytes ? human_size(section.file_bytes->length) : "—");
        column(4, section.virtual_range ? hex(section.virtual_range->offset) : "—");
        column(5, section.virtual_range ? human_size(section.virtual_range->length) : "—");
        if (ImGui::TableSetColumnIndex(6)) {
            if (section.executable) {
                cyui::badge(message("CODE").c_str(), cyui::Tone::accent);
                if (file_code(section)) {
                    ImGui::SameLine();
                    if (ImGui::SmallButton(label("Disassemble").c_str())) {
                        section_index = index;
                        disassemble = true;
                    }
                }
            } else {
                cyui::textFaint("%s", hex(section.flags).c_str());
            }
        }
    });
    return clicked;
}

void imports(const ExecutableImage& image, const char* filter) {
    if (image.imports.empty()) {
        dim("No imports.");
        return;
    }
    cyui::TextFilter query;
    query.query = filter ? filter : "";
    std::vector<std::size_t> rows;
    for (std::size_t i = 0; i < image.imports.size(); ++i) {
        const auto& entry = image.imports[i];
        if (!query.active() || query.matches(entry.name, entry.library)) rows.push_back(i);
    }
    const Table table("imports", {"Library", "Import", "Version", "Slot address"});
    table.rows(rows.size(), [&](std::size_t row) {
        const auto& entry = image.imports[rows[row]];
        column(0, entry.library);
        if (ImGui::TableSetColumnIndex(1)) {
            text(entry.ordinal ? "#" + std::to_string(*entry.ordinal) : entry.name);
            if (entry.delayed) {
                ImGui::SameLine();
                cyui::badge(message("DELAYED").c_str(), cyui::Tone::info);
            }
        }
        column(2, entry.version);
        column(3, address(entry.slot_address));
    });
}

std::optional<Range> symbols(const ExecutableImage& image, const char* filter) {
    std::optional<Range> clicked;
    if (image.symbols.empty()) {
        dim("No symbols.");
        return clicked;
    }
    cyui::TextFilter query;
    query.query = filter ? filter : "";
    std::vector<std::size_t> rows;
    for (std::size_t i = 0; i < image.symbols.size(); ++i) {
        if (!query.active() || query.matches(image.symbols[i].name, image.symbols[i].forward_target)) rows.push_back(i);
    }
    const Table table("symbols", {"Symbol", "Table", "Virtual address", "Raw value", "Size"});
    table.rows(rows.size(), [&](std::size_t row) {
        const auto& symbol = image.symbols[rows[row]];
        const auto* kind = symbol.table == SymbolTable::static_table ? "Static"
            : symbol.table == SymbolTable::dynamic_table ? "Dynamic" : "Export";
        if (ImGui::TableSetColumnIndex(0)) {
            if (link_row((symbol.name + "###symbol").c_str()) && symbol.virtual_address) {
                const auto offsets = va_to_file_offset(image, *symbol.virtual_address);
                if (offsets.size() == 1) clicked = Range{offsets.front(), std::max<Offset>(1, symbol.size.value_or(1))};
            }
        }
        column(1, message(kind));
        column(2, address(symbol.virtual_address));
        column(3, hex(symbol.raw_value));
        column(4, symbol.size ? grouped(*symbol.size) : "—");
    });
    return clicked;
}

const HexAnnotation* annotation_at(std::span<const HexAnnotation> annotations, Offset offset,
    std::vector<const HexAnnotation*>* path) {
    for (const auto& entry : annotations) {
        if (!entry.bytes.contains({offset, 1})) continue;
        if (path) path->push_back(&entry);
        if (const auto* child = annotation_at(entry.children, offset, path)) return child;
        return &entry;
    }
    return nullptr;
}

namespace {

void annotation_node(const HexAnnotation& entry, std::optional<Range>& clicked, std::optional<Offset> cursor) {
    const cyui::ScopedID scope(&entry);
    const bool leaf = entry.children.empty() && entry.source_extents.empty();
    auto flags = leaf ? ImGuiTreeNodeFlags_Leaf : ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick;
    flags |= ImGuiTreeNodeFlags_SpanAvailWidth;
    const bool here = cursor && entry.bytes.contains({*cursor, 1});
    if (here) flags |= ImGuiTreeNodeFlags_Selected;
    if (entry.kind == AnnotationKind::artifact) flags |= ImGuiTreeNodeFlags_DefaultOpen;
    const bool opened = ImGui::TreeNodeEx("entry", flags, "%s", entry.label.c_str());
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) clicked = entry.bytes;
    ImGui::SameLine();
    cyui::textFaint("%s", range_text(entry.bytes).c_str());
    if (!opened) return;
    for (const auto& extent : entry.source_extents) {
        cyui::textDim("%s %s", message("Physical range").c_str(), range_text(extent.physical).c_str());
    }
    for (const auto& child : entry.children) annotation_node(child, clicked, cursor);
    ImGui::TreePop();
}

} // namespace

std::optional<Range> annotation_tree(std::span<const HexAnnotation> annotations, std::optional<Offset> cursor) {
    std::optional<Range> clicked;
    if (annotations.empty()) {
        dim("No validated structure to show. Structures appear for validated PNG, BMP, WAV and ZIP artifacts.");
        return clicked;
    }
    for (const auto& annotation : annotations) annotation_node(annotation, clicked, cursor);
    return clicked;
}

} // namespace detail

using namespace detail;

std::optional<Range> draw_disassembly_view(const char* id, const DisassemblyResult& result) {
    const cyui::ScopedID scope(id);
    std::optional<Range> clicked;
    const auto& p = cyui::palette();
    const auto& list = result.instructions;
    if (result.reason != DisassemblyStop::complete) {
        const auto* reason = result.reason == DisassemblyStop::undecodable ? "Stopped at an undecodable byte"
            : result.reason == DisassemblyStop::byte_limit ? "Stopped at the byte limit" : "Stopped at the instruction limit";
        cyui::textDim("%s  %s", message(reason).c_str(), address(result.next_offset).c_str());
    }
    if (list.empty()) {
        dim("No decoded instructions.");
        return clicked;
    }
    const cyui::ScopedFont mono(cyui::monoFont());
    const Table table("instructions", {"File offset", "Virtual address", "Bytes", "Mnemonic", "Operands"});
    table.rows(list.size(), [&](std::size_t index) {
        const auto& instruction = list[index];
        if (ImGui::TableSetColumnIndex(0) && link_row((hex(instruction.file_bytes.offset) + "##instruction").c_str())) {
            clicked = instruction.file_bytes;
        }
        if (ImGui::TableSetColumnIndex(1)) cyui::textDim("%s", address(instruction.virtual_address).c_str());
        std::string bytes;
        for (const auto byte : instruction.bytes) {
            char pair[4];
            std::snprintf(pair, sizeof(pair), bytes.empty() ? "%02X" : " %02X", static_cast<unsigned>(byte));
            bytes += pair;
        }
        if (ImGui::TableSetColumnIndex(2)) cyui::textFaint("%s", bytes.c_str());
        if (ImGui::TableSetColumnIndex(3)) {
            const auto& m = instruction.mnemonic;
            const bool flow = m.starts_with("j") || m.starts_with("b") || m.starts_with("call") || m.starts_with("ret");
            cyui::textColoured(flow ? p.codeKeyword : p.codeFunction, "%s", m.c_str());
        }
        if (ImGui::TableSetColumnIndex(4)) cyui::textColoured(p.codeText, "%s", instruction.operands.c_str());
    });
    return clicked;
}

std::optional<Range> draw_diff_view(const char* id, const DiffResult& result) {
    const cyui::ScopedID scope(id);
    std::optional<Range> clicked;
    if (!result.complete) notice("The result reached a configured limit.");
    if (result.hunks.empty()) {
        notice("The compared ranges are identical.", cyui::Tone::success);
        return clicked;
    }
    const Table table("hunks", {"Change", "Primary range", "Comparison range"});
    table.rows(result.hunks.size(), [&](std::size_t index) {
        const auto& hunk = result.hunks[index];
        if (ImGui::TableSetColumnIndex(0)) {
            const auto* kind = hunk.kind == DiffKind::insertion ? "Insertion"
                : hunk.kind == DiffKind::deletion ? "Deletion" : "Replacement";
            if (link_row(("##hunk" + std::to_string(index)).c_str())) clicked = hunk.left;
            ImGui::SameLine();
            cyui::badge(message(kind).c_str(), hunk.kind == DiffKind::replacement ? cyui::Tone::warning
                : hunk.kind == DiffKind::insertion ? cyui::Tone::success : cyui::Tone::error);
        }
        column(1, range_text(hunk.left));
        column(2, range_text(hunk.right));
    });
    return clicked;
}

std::optional<Range> draw_artifacts_view(const char* id, const WorkspaceData& data) {
    const cyui::ScopedID scope(id);
    std::optional<Range> clicked;
    if (data.signatures) {
        const auto& report = *data.signatures;
        if (report.hits.empty()) dim("No file signatures found.");
        else {
            const Table table("signatures", {"Format", "Offset", "Size", "Status", "Detail"}, -1.0f, 10);
            table.rows(report.hits.size(), [&](std::size_t index) {
                const auto& hit = report.hits[index];
                const auto range = hit.bytes.value_or(hit.signature);
                if (ImGui::TableSetColumnIndex(0) && link_row((hit.format + "###format").c_str())) clicked = range;
                column(1, hex(range.offset));
                column(2, hit.bytes ? human_size(hit.bytes->length) : "—");
                if (ImGui::TableSetColumnIndex(3)) {
                    cyui::badge(message(verification_key(hit.verification)).c_str(), verification_tone(hit.verification));
                }
                if (ImGui::TableSetColumnIndex(4)) cyui::textDim("%s", hit.detail.c_str());
            });
        }
        if (!report.complete) notice("The result reached a configured limit.");
    }
    if (!data.annotations.empty() && cyui::beginSection(label("Structure").c_str(), true)) {
        if (auto range = annotation_tree(data.annotations, std::nullopt)) clicked = range;
        cyui::endSection();
    }
    if (data.fragments && cyui::beginSection(label("Fragment recoveries").c_str())) {
        for (const auto& recovery : data.fragments->recoveries) {
            const cyui::ScopedID item(&recovery);
            cyui::textDim("%s  %s  %s", fragment_format(recovery.format), human_size(recovery.size).c_str(),
                recovery.sha256.c_str());
            for (const auto& extent : recovery.extents) {
                if (range_link(extent.physical)) clicked = extent.physical;
            }
        }
        cyui::endSection();
    }
    return clicked;
}

std::optional<Range> draw_triage_view(const char* id, const WorkspaceData& data) {
    const cyui::ScopedID scope(id);
    std::optional<Range> clicked;
    if (data.entropy && cyui::beginSection(label("Entropy").c_str(), true)) {
        if (auto range = entropy_chart("entropy", *data.entropy, cyui::dp(120.0f), std::nullopt,
                data.source ? data.source->size() : 0)) {
            clicked = range;
        }
        cyui::endSection();
    }
    if (data.strings && cyui::beginSection(label("Strings").c_str(), true)) {
        const auto& report = *data.strings;
        if (report.hits.empty()) dim("No strings found.");
        else {
            const Table table("strings", {"Offset", "String"}, -1.0f, 10);
            table.rows(report.hits.size(), [&](std::size_t index) {
                const auto& hit = report.hits[index];
                if (ImGui::TableSetColumnIndex(0) && range_link(hit.bytes)) clicked = hit.bytes;
                column(1, hit.preview);
            });
        }
        if (!report.complete) notice("The result reached a configured limit.");
        cyui::endSection();
    }
    if (data.steganalysis && cyui::beginSection(label("Bit planes").c_str(), true)) {
        const auto& report = *data.steganalysis;
        cyui::textDim("%s %.*s · %s %u · %s %.5f", message("Channel").c_str(), static_cast<int>(report.channel.size()),
            report.channel.data(), message("Bit").c_str(), static_cast<unsigned>(report.bit), message("Bit entropy").c_str(),
            report.bits.entropy);
        cyui::endSection();
    }
    return clicked;
}

std::optional<Range> draw_executable_view(const char* id, const ExecutableInfo& executable, std::size_t& index,
    std::size_t& section) {
    const cyui::ScopedID scope(id);
    if (executable.images.empty()) {
        dim("No executable images found.");
        return {};
    }
    index = std::min(index, executable.images.size() - 1);
    const auto& image = executable.images[index];
    cyui::sectionTitle((std::string(format_name(executable.format)) + "  /  " + image.architecture + "  /  "
        + std::to_string(image.bits) + " bits").c_str());
    bool disassemble = false;
    return sections(image, section, disassemble);
}

} // namespace cybinarylab::ui
