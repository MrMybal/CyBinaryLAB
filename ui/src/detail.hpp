#pragma once

#include <cybinarylab/ui/workspace.hpp>
#include <cyui/Core.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdio>
#include <initializer_list>
#include <limits>
#include <string>

namespace cybinarylab::ui::detail {

struct Access {
    static auto& fields(HexViewState& state) noexcept { return state.f_; }
    static auto& fields(WorkspaceState& state) noexcept { return state.f_; }
    static const auto& fields(const WorkspaceState& state) noexcept { return state.f_; }
};

inline std::string message(const char* key) {
    return cyui::tr((std::string("cybinarylab.ui.") + key).c_str(), key);
}

inline std::string label(const char* key) {
    return cyui::trLabel((std::string("cybinarylab.ui.") + key).c_str(), key);
}

// A translated label with an icon in front, when the icon font is available.
inline std::string icon_label(const char* icon, const char* key) {
    if (!cyui::iconsAvailable()) return label(key);
    return std::string(icon) + "  " + label(key);
}

inline void text(std::string_view value) {
    if (value.empty()) ImGui::TextUnformatted("");
    else ImGui::TextUnformatted(value.data(), value.data() + value.size());
}

inline void dim(const char* key) {
    cyui::textDim("%s", message(key).c_str());
}

inline void faint(const char* key) {
    cyui::textFaint("%s", message(key).c_str());
}

inline void notice(const char* key, cyui::Tone tone = cyui::Tone::warning) {
    cyui::callout(tone, message(key).c_str());
}

inline std::string hex(Offset value) {
    std::array<char, 16> digits{};
    const auto end = std::to_chars(digits.data(), digits.data() + digits.size(), value, 16).ptr;
    std::string out = "0x";
    for (auto* c = digits.data(); c != end; ++c) out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(*c))));
    return out;
}

inline std::string address(std::optional<Offset> value) {
    return value ? hex(*value) : "—";
}

// 1234567 -> "1 234 567" (thin grouping keeps large counts readable in both languages).
inline std::string grouped(std::uint64_t value) {
    auto digits = std::to_string(value);
    std::string out;
    const auto lead = digits.size() % 3;
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i != 0 && (i - lead) % 3 == 0) out += "\xE2\x80\xAF"; // narrow no-break space
        out.push_back(digits[i]);
    }
    return out;
}

inline std::string human_size(std::uint64_t bytes) {
    constexpr const char* units[]{"B", "KiB", "MiB", "GiB", "TiB", "PiB"};
    if (bytes < 1024) return std::to_string(bytes) + " " + message("B");
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 5) {
        value /= 1024.0;
        ++unit;
    }
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), value < 10 ? "%.2f %s" : value < 100 ? "%.1f %s" : "%.0f %s", value,
        message(units[unit]).c_str());
    return buffer;
}

inline std::string range_text(Range range) {
    return hex(range.offset) + "  +" + grouped(range.length);
}

inline void column(int index, std::string_view value) {
    if (ImGui::TableSetColumnIndex(index)) text(value);
}

inline bool range_link(Range range) {
    const cyui::ScopedColor colour(ImGuiCol_Text, cyui::palette().accent);
    return ImGui::Selectable((hex(range.offset) + "##range").c_str(), false, ImGuiSelectableFlags_AllowOverlap);
}

inline bool link_row(const char* id, bool selected = false) {
    return ImGui::Selectable(id, selected, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap);
}

// A table that fills the region (height 0), a fixed height (> 0, screen pixels) or fits
// up to `rows` lines (height < 0).
class Table {
public:
    Table(const char* id, std::initializer_list<const char*> columns, float height = 0.0f, std::size_t rows = 12,
        ImGuiTableFlags extra = 0)
    {
        const auto& style = ImGui::GetStyle();
        if (height < 0.0f) {
            const auto row_height = ImGui::GetTextLineHeight() + 2 * style.CellPadding.y;
            height = row_height * static_cast<float>(1 + rows) + style.ScrollbarSize;
        }
        open_ = ImGui::BeginTable(id, static_cast<int>(columns.size()),
            ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_BordersOuterH
                | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX
                | ImGuiTableFlags_SizingFixedFit | extra,
            ImVec2(0, height));
        if (!open_) return;
        int index = 0;
        for (const auto* name : columns) {
            const bool last = ++index == static_cast<int>(columns.size());
            ImGui::TableSetupColumn(message(name).c_str(), last ? ImGuiTableColumnFlags_WidthStretch : 0);
        }
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
    }

    ~Table() { if (open_) ImGui::EndTable(); }
    Table(const Table&) = delete;
    Table& operator=(const Table&) = delete;
    [[nodiscard]] bool open() const noexcept { return open_; }

    template<class Draw>
    void rows(std::size_t count, Draw draw) const {
        if (!open_) return;
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(std::min<std::size_t>(count, std::numeric_limits<int>::max() - 1)));
        while (clipper.Step()) {
            for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; ++index) {
                const cyui::ScopedID row(index);
                ImGui::TableNextRow();
                draw(static_cast<std::size_t>(index));
            }
        }
    }

private:
    bool open_;
};

// Editable std::string for ImGui inputs (CyUI has no std::string field).
bool input_string(const char* id, std::string& value, const char* hint = nullptr, ImGuiInputTextFlags flags = 0);
bool input_multiline(const char* id, std::string& value, ImVec2 size, ImGuiInputTextFlags flags = 0);
std::string dos_time_text(std::uint32_t value);

// Highlights for the hex view and the actions of its context menu, shared by every page.
std::vector<HexHighlight> highlights(const WorkspaceData& data);
Request handle(HexCommand command, WorkspaceState& state, const WorkspaceData& data);
std::string export_name(const WorkspaceData& data, Range range);

// Page scaffolding shared by every workspace page.
void page_header(const char* title_key, const char* subtitle_key);
// "Whole file | Selection" switch; returns the range analyses should use.
Range scope_bar(WorkspaceState& state, const WorkspaceData& data);
// A large empty state with an optional primary action. Returns true when clicked.
bool empty_page(const char* icon, const char* title_key, const char* message_key, const char* action_key = nullptr,
    bool action_enabled = true);
// The analysis is running notice.
void busy_line(const WorkspaceData& data);
bool action_button(const char* key, bool disabled, bool primary = true);

const char* verification_key(Verification value);
cyui::Tone verification_tone(Verification value);
const char* format_name(ExecutableFormat format);
const char* fragment_format(FragmentFormat value);
bool file_code(const ExecutableSection& section);

// Charts and lists.
std::optional<Range> entropy_chart(const char* id, const std::vector<EntropyPoint>& points, float height,
    std::optional<Range> selection, Offset size);
std::optional<Range> search_results(const HexSearchResult& result);
std::optional<Range> sections(const ExecutableImage& image, std::size_t& section_index, bool& disassemble);
void imports(const ExecutableImage& image, const char* filter);
std::optional<Range> symbols(const ExecutableImage& image, const char* filter);
std::optional<Range> annotation_tree(std::span<const HexAnnotation> annotations, std::optional<Offset> cursor);
const HexAnnotation* annotation_at(std::span<const HexAnnotation> annotations, Offset offset,
    std::vector<const HexAnnotation*>* path = nullptr);

// Pages.
Request overview_page(WorkspaceState& state, const WorkspaceData& data);
Request hex_page(WorkspaceState& state, const WorkspaceData& data);
Request artifacts_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal);
Request strings_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal);
Request entropy_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal);
Request executable_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal);
Request disassembly_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal);
Request compare_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal);
Request bit_planes_page(WorkspaceState& state, const WorkspaceData& data);
Request carving_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal);
Request case_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal);
Request rules_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal);
Request volumes_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal);
Request inspector(WorkspaceState& state, const WorkspaceData& data);

} // namespace cybinarylab::ui::detail
