#pragma once

#include <cybinarylab/ui/workspace.hpp>
#include <cyui/Core.h>

#include <algorithm>
#include <charconv>
#include <initializer_list>
#include <limits>

namespace cybinarylab::ui::detail {

inline std::string message(const char* key) {
    return cyui::tr((std::string("cybinarylab.ui.") + key).c_str(), key);
}

inline std::string label(const char* key) {
    return cyui::trLabel((std::string("cybinarylab.ui.") + key).c_str(), key);
}

inline void text(std::string_view value) {
    if (value.empty()) ImGui::TextUnformatted("");
    else ImGui::TextUnformatted(value.data(), value.data() + value.size());
}

inline void dim(const char* key) {
    cyui::textDim("%s", message(key).c_str());
}

inline void notice(const char* key, cyui::Tone tone = cyui::Tone::warning) {
    cyui::callout(tone, message(key).c_str());
}

inline std::string hex(Offset value) {
    std::array<char, 16> digits{};
    const auto end = std::to_chars(digits.data(), digits.data() + digits.size(), value, 16).ptr;
    return "0x" + std::string(digits.data(), end);
}

inline std::string address(std::optional<Offset> value) {
    return value ? hex(*value) : "—";
}

inline std::string range_text(Range range) {
    return hex(range.offset) + " / " + std::to_string(range.length);
}

inline void column(int index, std::string_view value) {
    if (ImGui::TableSetColumnIndex(index)) text(value);
}

inline bool range_link(Range range) {
    return ImGui::Selectable((range_text(range) + "##range").c_str());
}

class Table {
public:
    Table(const char* id, std::initializer_list<const char*> columns, std::size_t count, std::size_t visible_rows = 12)
    {
        const auto& style = ImGui::GetStyle();
        const auto row_height = std::max(ImGui::GetTextLineHeightWithSpacing(),
            ImGui::GetTextLineHeight() + 2 * style.CellPadding.y);
        const auto height = row_height * static_cast<float>(1 + std::min(count, visible_rows)) + style.ScrollbarSize;
        open_ = ImGui::BeginTable(id, static_cast<int>(columns.size()),
            ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable
                | ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX | ImGuiTableFlags_SizingFixedFit,
            ImVec2(0, height));
        if (!open_) return;
        for (const auto* name : columns) ImGui::TableSetupColumn(message(name).c_str());
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
    }

    ~Table() { if (open_) ImGui::EndTable(); }
    Table(const Table&) = delete;
    Table& operator=(const Table&) = delete;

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

std::optional<Range> search_results(const HexSearchResult& result);
std::optional<Range> sections(const ExecutableImage& image, std::size_t& section_index);
void imports(const ExecutableImage& image);
std::optional<Range> symbols(const ExecutableImage& image);

} // namespace cybinarylab::ui::detail
