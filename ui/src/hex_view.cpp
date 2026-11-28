#include "detail.hpp"

#include <exception>
#include <ranges>

namespace cybinarylab::ui {
namespace {

using namespace detail;

HexCommand selection_menu(const ByteSource& source, HexViewState& state) {
    if (cyui::button(label("Selection actions").c_str())) ImGui::OpenPopup("selection actions");
    if (!ImGui::BeginPopup("selection actions")) return HexCommand::none;

    const auto selection = state.selection();
    HexCommand command = HexCommand::none;
    if (ImGui::MenuItem(label("Copy offset").c_str(), nullptr, false, selection.has_value())) {
        ImGui::SetClipboardText(hex(selection->offset).c_str());
    }
    if (ImGui::MenuItem(label("Select all").c_str(), "Ctrl+A")) state.select({0, source.size()});
    ImGui::Separator();
    if (ImGui::MenuItem(label("Find these bytes").c_str(), nullptr, false, selection && selection->length <= 64)) {
        command = HexCommand::find_selection;
    }
    if (ImGui::MenuItem(label("Analyze this selection").c_str(), nullptr, false, selection.has_value())) {
        command = HexCommand::analyze_selection;
    }
    if (ImGui::MenuItem(label("Add a bookmark").c_str(), "Ctrl+B", false, selection.has_value())) {
        command = HexCommand::bookmark_selection;
    }
    if (ImGui::MenuItem(label("Export selection…").c_str(), nullptr, false, selection.has_value())) {
        command = HexCommand::export_selection;
    }
    ImGui::EndPopup();
    return command;
}

} // namespace

void HexViewState::select(Range range) noexcept {
    range.length = std::max<Offset>(1, range.length);
    f_.selection = range;
    f_.scroll_to_selection = true;
}

void HexViewState::clear_selection() noexcept {
    f_.selection.reset();
    f_.scroll_to_selection = false;
    f_.widget.anchor.reset();
    f_.widget.caret.reset();
    f_.widget.reveal.reset();
    f_.widget.selecting = false;
}

HexCommand draw_hex_view(const char* id, HexViewState& state, const ByteSource& source,
    std::span<const HexHighlight> highlights, float height) {
    auto& f = Access::fields(state);
    const cyui::ScopedID scope(id);
    const auto size = source.size();
    f.hovered.reset();
    if (f.cached_source != &source || f.cached_size != size) {
        f.cached_source = &source;
        f.cached_size = size;
        f.cached_range = {};
        f.cached_bytes.clear();
        f.read_error.clear();
    }
    if (f.selection && f.selection->offset >= size) state.clear_selection();
    if (f.selection) f.selection->length = std::min(f.selection->length, size - f.selection->offset);

    const cyui::ScopedVar padding(ImGuiStyleVar_WindowPadding, cyui::dp(10.0f, 6.0f));
    const bool shown = ImGui::BeginChild("hex", ImVec2(0, height), ImGuiChildFlags_Borders,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    HexCommand command = HexCommand::none;
    if (shown && !f.read_error.empty()) {
        cyui::callout(cyui::Tone::error, f.read_error.c_str());
        if (cyui::button(label("Retry").c_str())) {
            f.read_error.clear();
            f.cached_range = {};
        }
    } else if (shown) {
        if (size != 0) {
            command = selection_menu(source, state);
            ImGui::SameLine();
        }
        if (f.scroll_to_selection && f.selection) {
            f.widget.anchor = f.selection->offset;
            f.widget.caret = f.selection->offset + (f.selection->length - 1);
            f.widget.reveal = f.widget.anchor;
            f.scroll_to_selection = false;
        }

        std::vector<cyui::HexHighlight> marks;
        marks.reserve(highlights.size());
        // HexView uses the first match. Later marks took precedence in the previous view.
        for (const auto& mark : std::views::reverse(highlights)) {
            marks.push_back({{mark.bytes.offset, std::max<Offset>(1, mark.bytes.length)}, static_cast<int>(mark.kind), {}});
        }
        const cyui::HexSource bytes{size, [&](Offset offset, std::uint8_t* destination, std::size_t count) -> std::size_t {
            const Range requested{offset, count};
            if (requested != f.cached_range) {
                f.cached_range = {};
                try {
                    f.cached_bytes.resize(count);
                    source.read(offset, f.cached_bytes);
                    f.cached_range = requested;
                } catch (const std::exception& error) {
                    f.read_error = error.what();
                    return 0;
                }
            }
            std::ranges::copy(f.cached_bytes, destination);
            return count;
        }};
        const auto result = cyui::hexView("bytes", f.widget, bytes, {}, {.highlights = {marks.data(), marks.size()}});
        f.selection = result.selection ? std::optional(Range{result.selection->offset, result.selection->length}) : std::nullopt;
        f.hovered = result.hovered;
        if (f.hovered && !f.widget.selecting) {
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)
                && !(f.selection && f.selection->contains({*f.hovered, 1}))) {
                f.widget.anchor = f.widget.caret = f.hovered;
                f.selection = Range{*f.hovered, 1};
            }
            const auto tip = message("Offset") + "  " + hex(*f.hovered) + "  (" + grouped(*f.hovered) + ")";
            ImGui::SetTooltip("%s", tip.c_str());
        }
        if (size != 0 && !ImGui::GetIO().WantTextInput && ImGui::IsWindowFocused()
            && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_A)) {
            state.select({0, size});
        }
    }
    ImGui::EndChild();
    return command;
}

} // namespace cybinarylab::ui
