#include "detail.hpp"

#include <bit>
#include <cctype>
#include <cmath>

namespace cybinarylab::ui {
namespace {

using namespace detail;

constexpr Offset copy_limit = 1ull << 20;

struct Geometry {
    float char_width{};
    float row_height{};
    float left{};       // Content origin.
    float header_top{};
    float data_top{};
    float data_bottom{};
    float offset_x{};
    float hex_x{};
    float ascii_x{};
    float data_right{};  // Right edge of the interactive byte area.
    float scrollbar_x{};
    Offset per_row{16};
    int digits{8};
    Offset rows_visible{1};

    [[nodiscard]] float hex_cell(Offset column) const {
        return hex_x + static_cast<float>(column) * 3 * char_width + (column >= per_row / 2 ? char_width : 0.0f);
    }
    [[nodiscard]] float ascii_cell(Offset column) const {
        return ascii_x + static_cast<float>(column) * char_width;
    }
};

Offset clamp_top(Offset row, Offset total_rows, Offset visible) {
    const auto last = total_rows > visible ? total_rows - visible : 0;
    return std::min(row, last);
}

std::string offset_text(Offset value, int digits) {
    char buffer[24];
    std::snprintf(buffer, sizeof(buffer), "%0*llX", digits, static_cast<unsigned long long>(value));
    return buffer;
}

std::string copy_hex(const ByteSource& source, Range range) {
    const auto bytes = read_bytes(source, {range.offset, std::min(range.length, copy_limit)}, copy_limit);
    std::string out;
    out.reserve(bytes.size() * 3);
    char pair[4];
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        std::snprintf(pair, sizeof(pair), i == 0 ? "%02X" : " %02X", static_cast<unsigned>(bytes[i]));
        out += pair;
    }
    return out;
}

std::string copy_text(const ByteSource& source, Range range) {
    const auto bytes = read_bytes(source, {range.offset, std::min(range.length, copy_limit)}, copy_limit);
    std::string out;
    out.reserve(bytes.size());
    for (const auto byte : bytes) out.push_back(byte >= 0x20 && byte < 0x7f ? static_cast<char>(byte) : '.');
    return out;
}

void copy_to_clipboard(const std::string& value, Range range) {
    ImGui::SetClipboardText(value.c_str());
    if (range.length > copy_limit) cyui::notify(message("Only the first MiB was copied.").c_str(), cyui::Tone::warning);
    else cyui::notify(message("Copied to the clipboard").c_str(), cyui::Tone::success, 2.0f);
}

ImU32 mark_colour(HexMark kind) {
    const auto& p = cyui::palette();
    switch (kind) {
    case HexMark::search: return cyui::alpha(p.warning, 0.30f);
    case HexMark::artifact: return cyui::alpha(p.info, 0.14f);
    case HexMark::difference: return cyui::alpha(p.error, 0.22f);
    case HexMark::bookmark: return cyui::alpha(p.success, 0.28f);
    }
    return cyui::alpha(p.info, 0.2f);
}

ImU32 tick_colour(HexMark kind) {
    const auto& p = cyui::palette();
    switch (kind) {
    case HexMark::search: return p.warning;
    case HexMark::artifact: return p.info;
    case HexMark::difference: return p.error;
    case HexMark::bookmark: return p.success;
    }
    return p.info;
}

// Paints the part of `range` that falls in the row starting at row_offset.
void paint_run(ImDrawList* list, const Geometry& g, Offset row_offset, Offset row_length, Range range, float y,
    ImU32 colour, bool rounded) {
    if (range.length == 0) return;
    const auto begin = std::max(range.offset, row_offset);
    const auto range_end = range.offset + range.length < range.offset ? std::numeric_limits<Offset>::max()
                                                                       : range.offset + range.length;
    const auto end = std::min(range_end, row_offset + row_length);
    if (begin >= end) return;
    const auto first = begin - row_offset;
    const auto last = end - 1 - row_offset;
    const auto radius = rounded ? cyui::dp(2.0f) : 0.0f;
    const auto pad = g.char_width * 0.5f;
    list->AddRectFilled(ImVec2(g.hex_cell(first) - pad * 0.6f, y), ImVec2(g.hex_cell(last) + 2 * g.char_width + pad * 0.6f,
        y + g.row_height), colour, radius);
    list->AddRectFilled(ImVec2(g.ascii_cell(first), y), ImVec2(g.ascii_cell(last) + g.char_width, y + g.row_height),
        colour, radius);
}

} // namespace

void HexViewState::select(Range range) noexcept {
    range.length = std::max<Offset>(1, range.length);
    f_.selection = range;
    f_.anchor = range.offset;
    f_.scroll_to_selection = true;
}

void HexViewState::clear_selection() noexcept {
    f_.selection.reset();
    f_.dragging = false;
}

HexCommand draw_hex_view(const char* id, HexViewState& state, const ByteSource& source,
    std::span<const HexHighlight> highlights, float height) {
    auto& f = Access::fields(state);
    const cyui::ScopedID scope(id);
    const auto& p = cyui::palette();
    const auto size = source.size();
    if (f.cached_source != &source || f.cached_size != size) {
        f.cached_source = &source;
        f.cached_size = size;
        f.cached_range = {};
        f.cached_bytes.clear();
        f.read_error.clear();
    }
    if (size == 0) {
        state.clear_selection();
        f.hovered.reset();
        cyui::emptyState(message("Empty source").c_str(), message("There are no bytes to display.").c_str());
        return HexCommand::none;
    }
    if (f.selection && f.selection->offset >= size) state.clear_selection();
    if (f.selection) f.selection->length = std::min(f.selection->length, size - f.selection->offset);
    f.anchor = std::min(f.anchor, size - 1);

    HexCommand command = HexCommand::none;
    const cyui::ScopedColor ground(ImGuiCol_ChildBg, p.bg0);
    const cyui::ScopedVar padding(ImGuiStyleVar_WindowPadding, cyui::dp(10.0f, 6.0f));
    const bool shown = ImGui::BeginChild("hex", ImVec2(0, height), ImGuiChildFlags_Borders,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (!shown) {
        ImGui::EndChild();
        return command;
    }
    if (!f.read_error.empty()) {
        cyui::callout(cyui::Tone::error, f.read_error.c_str());
        if (cyui::button(label("Retry").c_str())) {
            f.read_error.clear();
            f.cached_range = {};
        }
        ImGui::EndChild();
        return command;
    }

    auto& io = ImGui::GetIO();
    auto* list = ImGui::GetWindowDrawList();
    const auto focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
    const auto origin = ImGui::GetCursorScreenPos();
    const auto avail = ImGui::GetContentRegionAvail();

    Geometry g;
    {
        const cyui::ScopedFont mono(cyui::monoFont());
        g.char_width = ImGui::CalcTextSize("0").x;
        g.row_height = ImGui::GetTextLineHeight() + cyui::dp(4.0f);
    }
    g.digits = std::max(8, static_cast<int>((std::bit_width(size - 1) + 3) / 4));
    const auto scrollbar_width = cyui::dp(12.0f);
    const auto needed = [&](Offset per_row) {
        return (static_cast<float>(g.digits) + 2 + 3 * static_cast<float>(per_row) + 1 + 2 + static_cast<float>(per_row))
            * g.char_width + scrollbar_width + cyui::dp(8.0f);
    };
    g.per_row = needed(16) <= avail.x ? 16 : 8;
    g.left = origin.x;
    g.header_top = origin.y;
    g.data_top = origin.y + g.row_height + cyui::dp(2.0f);
    g.data_bottom = origin.y + avail.y;
    g.offset_x = g.left;
    g.hex_x = g.offset_x + (static_cast<float>(g.digits) + 2) * g.char_width;
    g.ascii_x = g.hex_cell(g.per_row - 1) + 4 * g.char_width;
    g.scrollbar_x = origin.x + avail.x - scrollbar_width;
    g.data_right = g.scrollbar_x - cyui::dp(4.0f);
    g.rows_visible = std::max<Offset>(1, static_cast<Offset>(std::max(0.0f, g.data_bottom - g.data_top) / g.row_height));

    const auto total_rows = (size + g.per_row - 1) / g.per_row;
    auto top_row = clamp_top(f.top / g.per_row, total_rows, g.rows_visible);
    const auto ensure_visible = [&](Offset offset, bool centre) {
        const auto row = offset / g.per_row;
        if (row >= top_row && row < top_row + g.rows_visible) return;
        const auto lead = centre ? g.rows_visible / 3 : (row < top_row ? 0 : g.rows_visible - 1);
        top_row = clamp_top(row > lead ? row - lead : 0, total_rows, g.rows_visible);
    };
    if (f.scroll_to_selection && f.selection) ensure_visible(f.selection->offset, true);
    f.scroll_to_selection = false;

    const auto hit = [&](ImVec2 position, bool clamp) -> std::optional<Offset> {
        if (!clamp && (position.y < g.data_top || position.y >= g.data_bottom || position.x < g.hex_x - g.char_width
                || position.x >= g.data_right)) return std::nullopt;
        auto relative_row = std::floor((position.y - g.data_top) / g.row_height);
        relative_row = std::clamp(relative_row, 0.0f, static_cast<float>(g.rows_visible - 1));
        Offset column{};
        if (position.x >= g.ascii_x - g.char_width) {
            const auto c = std::floor((position.x - g.ascii_x) / g.char_width);
            column = static_cast<Offset>(std::clamp(c, 0.0f, static_cast<float>(g.per_row - 1)));
        } else {
            auto x = position.x - g.hex_x + g.char_width * 0.5f;
            if (x > static_cast<float>(g.per_row / 2) * 3 * g.char_width) x -= g.char_width;
            const auto c = std::floor(x / (3 * g.char_width));
            column = static_cast<Offset>(std::clamp(c, 0.0f, static_cast<float>(g.per_row - 1)));
        }
        const auto offset = (top_row + static_cast<Offset>(relative_row)) * g.per_row + column;
        if (offset >= size) return clamp ? std::optional<Offset>(size - 1) : std::nullopt;
        return offset;
    };
    const auto cursor = [&]() -> Offset {
        if (!f.selection) return 0;
        return f.selection->offset == f.anchor ? f.selection->offset + f.selection->length - 1 : f.selection->offset;
    };
    const auto select_to = [&](Offset to) {
        const auto first = std::min(f.anchor, to);
        const auto last = std::max(f.anchor, to);
        f.selection = Range{first, last - first + 1};
    };

    // Pointer: click, shift-click, drag, wheel, context menu.
    ImGui::SetCursorScreenPos(origin);
    ImGui::InvisibleButton("##bytes", ImVec2(std::max(1.0f, g.data_right - origin.x), std::max(1.0f, avail.y)),
        ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const auto hovered = ImGui::IsItemHovered();
    const auto mouse = io.MousePos;
    f.hovered = hovered ? hit(mouse, false) : std::nullopt;
    if (hovered && io.MouseWheel != 0.0f) {
        const auto lines = static_cast<std::int64_t>(std::lround(io.MouseWheel * 3.0f * (io.KeyShift ? 8.0f : 1.0f)));
        if (lines > 0) top_row = top_row > static_cast<Offset>(lines) ? top_row - static_cast<Offset>(lines) : 0;
        else top_row = clamp_top(top_row + static_cast<Offset>(-lines), total_rows, g.rows_visible);
    }
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
        if (const auto offset = hit(mouse, false)) {
            if (io.KeyShift && f.selection) select_to(*offset);
            else {
                f.anchor = *offset;
                f.selection = Range{*offset, 1};
            }
            f.dragging = true;
        }
    }
    if (f.dragging) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) f.dragging = false;
        else {
            if (mouse.y < g.data_top && top_row > 0) --top_row;
            else if (mouse.y >= g.data_bottom) top_row = clamp_top(top_row + 1, total_rows, g.rows_visible);
            if (const auto offset = hit(mouse, true)) select_to(*offset);
        }
    }
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
        if (const auto offset = hit(mouse, false); offset && !(f.selection && f.selection->contains({*offset, 1}))) {
            f.anchor = *offset;
            f.selection = Range{*offset, 1};
        }
        ImGui::OpenPopup("hex menu");
    }

    // Keyboard, while the view has the focus.
    if (focused && !ImGui::GetIO().WantTextInput) {
        const auto move = [&](std::int64_t delta, bool to_absolute = false, Offset absolute = 0) {
            const auto from = cursor();
            Offset to = absolute;
            if (!to_absolute) {
                if (delta < 0) to = from > static_cast<Offset>(-delta) ? from - static_cast<Offset>(-delta) : 0;
                else to = std::min(size - 1, from + static_cast<Offset>(delta));
            }
            if (io.KeyShift && f.selection) select_to(to);
            else {
                f.anchor = to;
                f.selection = Range{to, 1};
            }
            ensure_visible(to, false);
        };
        const auto page = static_cast<std::int64_t>(g.rows_visible * g.per_row);
        const auto row = static_cast<std::int64_t>(g.per_row);
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) move(-1);
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) move(1);
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) move(-row);
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) move(row);
        if (ImGui::IsKeyPressed(ImGuiKey_PageUp)) move(-page);
        if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) move(page);
        if (ImGui::IsKeyPressed(ImGuiKey_Home)) move(0, true, io.KeyCtrl ? 0 : cursor() - cursor() % g.per_row);
        if (ImGui::IsKeyPressed(ImGuiKey_End)) {
            move(0, true, io.KeyCtrl ? size - 1 : std::min(size - 1, cursor() - cursor() % g.per_row + g.per_row - 1));
        }
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_A, false)) {
            f.anchor = 0;
            f.selection = Range{0, size};
        }
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C, false) && f.selection) {
            try {
                copy_to_clipboard(copy_hex(source, *f.selection), *f.selection);
            } catch (const std::exception& error) {
                cyui::notify(error.what(), cyui::Tone::error);
            }
        }
    }

    // Scrollbar, with markers for the highlights and the selection.
    const auto track_top = g.data_top;
    const auto track_height = std::max(1.0f, g.data_bottom - g.data_top);
    const auto last_top = total_rows > g.rows_visible ? total_rows - g.rows_visible : 0;
    const auto grab_height = last_top == 0 ? track_height
        : std::clamp(track_height * static_cast<float>(static_cast<double>(g.rows_visible) / static_cast<double>(total_rows)),
              cyui::dp(28.0f), track_height);
    ImGui::SetCursorScreenPos(ImVec2(g.scrollbar_x, track_top));
    ImGui::InvisibleButton("##scrollbar", ImVec2(scrollbar_width, track_height));
    const auto scrollbar_hovered = ImGui::IsItemHovered();
    if (scrollbar_hovered && io.MouseWheel != 0.0f) {
        const auto lines = static_cast<std::int64_t>(std::lround(io.MouseWheel * 3.0f));
        if (lines > 0) top_row = top_row > static_cast<Offset>(lines) ? top_row - static_cast<Offset>(lines) : 0;
        else top_row = clamp_top(top_row + static_cast<Offset>(-lines), total_rows, g.rows_visible);
    }
    const auto grab_y = [&] {
        if (last_top == 0) return track_top;
        return track_top + (track_height - grab_height)
            * static_cast<float>(static_cast<double>(top_row) / static_cast<double>(last_top));
    };
    if (ImGui::IsItemActivated() && last_top != 0) {
        const auto y = grab_y();
        if (mouse.y >= y && mouse.y < y + grab_height) f.scrollbar_grab = mouse.y - y;
        else f.scrollbar_grab = grab_height * 0.5f;
        f.dragging_scrollbar = true;
    }
    if (f.dragging_scrollbar) {
        if (!ImGui::IsItemActive()) f.dragging_scrollbar = false;
        else if (last_top != 0) {
            const auto t = std::clamp((mouse.y - track_top - f.scrollbar_grab) / std::max(1.0f, track_height - grab_height),
                0.0f, 1.0f);
            top_row = std::min(last_top, static_cast<Offset>(std::llround(static_cast<double>(t) * static_cast<double>(last_top))));
        }
    }
    f.top = top_row * g.per_row;

    // Read the visible rows only.
    const Range visible{f.top, std::min(g.rows_visible * g.per_row, size - f.top)};
    if (f.cached_range != visible) {
        try {
            f.cached_bytes = read_bytes(source, visible, visible.length);
            f.cached_range = visible;
        } catch (const std::exception& error) {
            f.cached_bytes.clear();
            f.cached_range = {};
            f.read_error = error.what();
        }
    }

    // Highlights that touch the visible rows.
    std::vector<const HexHighlight*> marks;
    for (const auto& mark : highlights) {
        const auto end = mark.bytes.offset + std::max<Offset>(1, mark.bytes.length);
        if (mark.bytes.offset < visible.offset + visible.length && end > visible.offset) marks.push_back(&mark);
    }

    list->PushClipRect(origin, ImVec2(origin.x + avail.x, origin.y + avail.y), true);
    {
        const cyui::ScopedFont mono(cyui::monoFont());
        const auto text_y = (g.row_height - ImGui::GetTextLineHeight()) * 0.5f;
        // Column header.
        const auto hovered_column = f.hovered ? std::optional<Offset>(*f.hovered % g.per_row) : std::nullopt;
        list->AddText(ImVec2(g.offset_x, g.header_top + text_y), p.textFaint, message("Offset").c_str());
        for (Offset column = 0; column < g.per_row; ++column) {
            char label_text[4];
            std::snprintf(label_text, sizeof(label_text), "%02X", static_cast<unsigned>(column));
            const auto colour = hovered_column == column ? p.accent : p.textFaint;
            list->AddText(ImVec2(g.hex_cell(column), g.header_top + text_y), colour, label_text);
            char ascii_label[2]{"0123456789ABCDEF"[column], 0};
            list->AddText(ImVec2(g.ascii_cell(column), g.header_top + text_y), colour, ascii_label);
        }
        list->AddLine(ImVec2(origin.x, g.data_top - cyui::dp(1.0f)), ImVec2(g.data_right, g.data_top - cyui::dp(1.0f)),
            p.line);
        const auto divider_x = g.hex_x - g.char_width * 1.2f;
        const auto ascii_divider = g.ascii_x - g.char_width * 1.6f;
        list->AddLine(ImVec2(divider_x, origin.y), ImVec2(divider_x, g.data_bottom), p.line);
        list->AddLine(ImVec2(ascii_divider, origin.y), ImVec2(ascii_divider, g.data_bottom), p.line);

        const auto cursor_offset = f.selection ? std::optional<Offset>(cursor()) : std::nullopt;
        for (Offset row = 0; row < g.rows_visible; ++row) {
            const auto row_offset = f.top + row * g.per_row;
            if (row_offset >= size) break;
            const auto row_length = std::min(g.per_row, size - row_offset);
            const auto y = g.data_top + static_cast<float>(row) * g.row_height;
            const auto relative = row_offset - visible.offset;
            const bool readable = f.cached_range == visible && relative + row_length <= f.cached_bytes.size();

            for (const auto* mark : marks) {
                paint_run(list, g, row_offset, row_length, {mark->bytes.offset, std::max<Offset>(1, mark->bytes.length)},
                    y, mark_colour(mark->kind), false);
            }
            if (f.selection) paint_run(list, g, row_offset, row_length, *f.selection, y, cyui::alpha(p.accent, 0.42f), true);
            if (f.hovered && *f.hovered >= row_offset && *f.hovered < row_offset + row_length) {
                paint_run(list, g, row_offset, row_length, {*f.hovered, 1}, y, cyui::alpha(p.text, 0.10f), true);
            }

            const bool cursor_row = cursor_offset && *cursor_offset >= row_offset && *cursor_offset < row_offset + row_length;
            list->AddText(ImVec2(g.offset_x, y + text_y), cursor_row ? p.accent : p.textDim,
                offset_text(row_offset, g.digits).c_str());
            if (!readable) continue;
            for (Offset column = 0; column < row_length; ++column) {
                const auto value = f.cached_bytes[static_cast<std::size_t>(relative + column)];
                char pair[3];
                std::snprintf(pair, sizeof(pair), "%02X", static_cast<unsigned>(value));
                const bool printable = value >= 0x20 && value < 0x7f;
                const auto colour = value == 0 ? p.textFaint : printable ? p.text : p.textDim;
                list->AddText(ImVec2(g.hex_cell(column), y + text_y), colour, pair);
                const char glyph[2]{printable ? static_cast<char>(value) : '.', 0};
                list->AddText(ImVec2(g.ascii_cell(column), y + text_y), printable ? p.text : p.textFaint, glyph);
            }
            if (cursor_row) {
                const auto column = *cursor_offset - row_offset;
                const auto pad = g.char_width * 0.3f;
                list->AddRect(ImVec2(g.hex_cell(column) - pad, y), ImVec2(g.hex_cell(column) + 2 * g.char_width + pad,
                    y + g.row_height), p.accent, cyui::dp(2.0f), 0, cyui::dp(1.5f));
                list->AddRect(ImVec2(g.ascii_cell(column), y), ImVec2(g.ascii_cell(column) + g.char_width, y + g.row_height),
                    p.accent, cyui::dp(2.0f), 0, cyui::dp(1.0f));
            }
        }
    }

    // Scrollbar track, markers and grab.
    const ImVec2 track_min(g.scrollbar_x + cyui::dp(2.0f), track_top);
    const ImVec2 track_max(g.scrollbar_x + scrollbar_width - cyui::dp(2.0f), track_top + track_height);
    list->AddRectFilled(track_min, track_max, p.bg1, cyui::dp(3.0f));
    const auto tick = [&](Offset offset, ImU32 colour) {
        const auto y = track_top + track_height * static_cast<float>(static_cast<double>(offset) / static_cast<double>(size));
        list->AddRectFilled(ImVec2(track_min.x, y - cyui::dp(1.0f)), ImVec2(track_max.x, y + cyui::dp(1.0f)), colour);
    };
    std::size_t ticks = 0;
    for (const auto& mark : highlights) {
        if (++ticks > 4096) break;
        tick(mark.bytes.offset, cyui::alpha(tick_colour(mark.kind), 0.85f));
    }
    if (last_top != 0) {
        const auto y = grab_y();
        const auto grab_colour = f.dragging_scrollbar ? p.accent : scrollbar_hovered ? p.accentDim : p.bg5;
        list->AddRectFilled(ImVec2(track_min.x, y), ImVec2(track_max.x, y + grab_height), cyui::alpha(grab_colour, 0.85f),
            cyui::dp(3.0f));
    }
    if (f.selection) tick(f.selection->offset, p.accent);
    list->PopClipRect();

    if (f.hovered && !f.dragging) {
        const auto tip = message("Offset") + "  " + hex(*f.hovered) + "  (" + grouped(*f.hovered) + ")";
        cyui::tooltip(tip.c_str());
    }

    if (ImGui::BeginPopup("hex menu")) {
        const bool has = f.selection.has_value();
        try {
            if (ImGui::MenuItem(label("Copy as hex").c_str(), "Ctrl+C", false, has)) {
                copy_to_clipboard(copy_hex(source, *f.selection), *f.selection);
            }
            if (ImGui::MenuItem(label("Copy as text").c_str(), nullptr, false, has)) {
                copy_to_clipboard(copy_text(source, *f.selection), *f.selection);
            }
            if (ImGui::MenuItem(label("Copy offset").c_str(), nullptr, false, has)) {
                ImGui::SetClipboardText(hex(f.selection->offset).c_str());
            }
        } catch (const std::exception& error) {
            cyui::notify(error.what(), cyui::Tone::error);
        }
        if (ImGui::MenuItem(label("Select all").c_str(), "Ctrl+A")) {
            f.anchor = 0;
            f.selection = Range{0, size};
        }
        ImGui::Separator();
        if (ImGui::MenuItem(label("Find these bytes").c_str(), nullptr, false, has && f.selection->length <= 64)) {
            command = HexCommand::find_selection;
        }
        if (ImGui::MenuItem(label("Analyze this selection").c_str(), nullptr, false, has)) {
            command = HexCommand::analyze_selection;
        }
        if (ImGui::MenuItem(label("Add a bookmark").c_str(), "Ctrl+B", false, has)) command = HexCommand::bookmark_selection;
        if (ImGui::MenuItem(label("Export selection…").c_str(), nullptr, false, has)) command = HexCommand::export_selection;
        ImGui::EndPopup();
    }
    ImGui::EndChild();
    return command;
}

} // namespace cybinarylab::ui
