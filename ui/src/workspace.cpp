#include "detail.hpp"

namespace cybinarylab::ui {
namespace detail {

void page_header(const char* title_key, const char* subtitle_key) {
    cyui::heading(message(title_key).c_str(), 1);
    if (subtitle_key) {
        const cyui::ScopedFont small(nullptr, 0.92f);
        ImGui::PushTextWrapPos(0.0f);
        cyui::textDim("%s", message(subtitle_key).c_str());
        ImGui::PopTextWrapPos();
    }
    cyui::space(6.0f);
}

Range scope_bar(WorkspaceState& state, const WorkspaceData& data) {
    auto& f = Access::fields(state);
    const auto extent = data.source->extent();
    const auto selection = state.selection();
    const bool valid = selection && extent.contains(*selection);
    if (!valid) f.scope_selection = false;
    int scope = f.scope_selection ? 1 : 0;
    const auto whole = message("Whole file");
    const auto part = message("Selection");
    const char* labels[]{whole.c_str(), part.c_str()};
    cyui::textDim("%s", message("Scope").c_str());
    ImGui::SameLine();
    {
        const cyui::ScopedDisabled disabled(!valid);
        if (cyui::segmented("scope", labels, 2, &scope, cyui::dp(220))) f.scope_selection = scope == 1;
    }
    if (!valid) cyui::tooltip(message("Select bytes in the hex view to limit analyses to them.").c_str());
    ImGui::SameLine();
    const auto range = f.scope_selection && valid ? *selection : extent;
    cyui::textFaint("%s", range_text(range).c_str());
    return range;
}

bool empty_page(const char* icon, const char* title_key, const char* message_key, const char* action_key,
    bool action_enabled) {
    const auto avail = ImGui::GetContentRegionAvail();
    const auto start = ImGui::GetCursorPos();
    const auto top = start.y + std::max(cyui::dp(24.0f), avail.y * 0.22f);
    ImGui::SetCursorPosY(top);
    if (icon && cyui::iconsAvailable()) {
        const cyui::ScopedFont big(cyui::uiFont(), 2.6f);
        const auto width = ImGui::CalcTextSize(icon).x;
        ImGui::SetCursorPosX(start.x + (avail.x - width) * 0.5f);
        cyui::textFaint("%s", icon);
    }
    {
        const cyui::ScopedFont bold(cyui::boldFont(), 1.15f);
        const auto title = message(title_key);
        ImGui::SetCursorPosX(start.x + std::max(0.0f, (avail.x - ImGui::CalcTextSize(title.c_str()).x) * 0.5f));
        text(title);
    }
    const auto body = message(message_key);
    const auto wrap = std::min(avail.x - cyui::dp(32.0f), cyui::dp(460.0f));
    const auto size = ImGui::CalcTextSize(body.c_str(), nullptr, false, wrap);
    ImGui::SetCursorPosX(start.x + std::max(0.0f, (avail.x - size.x) * 0.5f));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrap);
    cyui::textDim("%s", body.c_str());
    ImGui::PopTextWrapPos();
    if (!action_key) return false;
    cyui::space(10.0f);
    const auto button = label(action_key);
    ImGui::SetCursorPosX(start.x + std::max(0.0f, (avail.x - cyui::buttonWidth(button.c_str())) * 0.5f));
    const cyui::ScopedDisabled disabled(!action_enabled);
    return cyui::primaryButton(button.c_str());
}

void busy_line(const WorkspaceData& data) {
    if (!data.busy) return;
    cyui::spinner("busy", 6.0f);
    ImGui::SameLine();
    const auto activity = data.activity.empty() ? message("Analysis in progress") : std::string(data.activity);
    cyui::textDim("%s", activity.c_str());
}

bool action_button(const char* key, bool disabled, bool primary) {
    const cyui::ScopedDisabled lock(disabled);
    return primary ? cyui::primaryButton(label(key).c_str()) : cyui::button(label(key).c_str());
}

} // namespace detail

namespace {

using namespace detail;

struct PageInfo {
    Page page;
    const char* icon;
    const char* title;
    const char* group;
};

const std::array<PageInfo, page_count> pages{{
    {Page::overview, cyui::icon::home, "Overview", "EVIDENCE"},
    {Page::hex, cyui::icon::grid, "Hex view", "EVIDENCE"},
    {Page::case_file, cyui::icon::flag, "Case", "EVIDENCE"},
    {Page::artifacts, cyui::icon::library, "Artifacts", "ANALYSIS"},
    {Page::strings, cyui::icon::rename, "Strings", "ANALYSIS"},
    {Page::entropy, cyui::icon::equalizer, "Entropy", "ANALYSIS"},
    {Page::executable, cyui::icon::tiles, "Executable", "ANALYSIS"},
    {Page::disassembly, cyui::icon::code, "Disassembly", "ANALYSIS"},
    {Page::rules, cyui::icon::filter, "Rules", "ANALYSIS"},
    {Page::volumes, cyui::icon::folder, "Volumes", "ADVANCED"},
    {Page::compare, cyui::icon::viewAll, "Compare", "ADVANCED"},
    {Page::bit_planes, cyui::icon::photo, "Bit planes", "ADVANCED"},
    {Page::carving, cyui::icon::crop, "Carving", "ADVANCED"},
}};

std::string count_badge(std::size_t count, bool complete = true) {
    if (count == 0) return {};
    return (count >= 10'000 ? std::to_string(count / 1000) + "k" : std::to_string(count)) + (complete ? "" : "+");
}

std::string page_badge(Page page, const WorkspaceData& data) {
    switch (page) {
    case Page::artifacts:
        return data.signatures ? count_badge(data.signatures->hits.size(), data.signatures->complete) : std::string{};
    case Page::strings:
        return data.strings ? count_badge(data.strings->hits.size(), data.strings->complete) : std::string{};
    case Page::executable:
        return data.executable && !data.executable->images.empty() ? format_name(data.executable->format) : std::string{};
    case Page::disassembly:
        return data.disassembly.result ? count_badge(data.disassembly.result->instructions.size()) : std::string{};
    case Page::compare:
        return data.diff ? count_badge(data.diff->hunks.size(), data.diff->complete) : std::string{};
    case Page::carving:
        return data.fragments ? count_badge(data.fragments->recoveries.size()) : std::string{};
    case Page::hex:
        return data.search ? count_badge(data.search->hits.size(), data.search->complete) : std::string{};
    case Page::case_file: return count_badge(data.case_file.bookmarks.size());
    case Page::rules: return data.rule_matches ? count_badge(data.rule_matches->matches.size()) : std::string{};
    case Page::volumes:
        if (data.volume) return data.volume->kind;
        return data.partitions ? count_badge(data.partitions->partitions.size()) : std::string{};
    default: return {};
    }
}

} // namespace

namespace detail {

std::vector<HexHighlight> highlights(const WorkspaceData& data) {
    std::vector<HexHighlight> out;
    if (data.signatures) {
        for (const auto& hit : data.signatures->hits) {
            out.push_back({hit.bytes.value_or(hit.signature), HexMark::artifact});
        }
    }
    if (data.diff) {
        for (const auto& hunk : data.diff->hunks) out.push_back({hunk.left, HexMark::difference});
    }
    if (data.rule_matches) {
        for (const auto& match : data.rule_matches->matches) {
            for (const auto& hit : match.strings) out.push_back({hit.bytes, HexMark::search});
        }
    }
    if (data.search) {
        for (const auto& hit : data.search->hits) out.push_back({hit, HexMark::search});
    }
    for (const auto& bookmark : data.case_file.bookmarks) out.push_back({bookmark.bytes, HexMark::bookmark});
    return out;
}

std::string export_name(const WorkspaceData& data, Range range) {
    std::string stem(data.source_name.empty() ? std::string_view("evidence") : data.source_name);
    if (const auto dot = stem.find_last_of('.'); dot != std::string::npos && dot != 0) stem.resize(dot);
    return stem + "_" + hex(range.offset) + "_" + std::to_string(range.length) + ".bin";
}

Request handle(HexCommand command, WorkspaceState& state, const WorkspaceData& data) {
    auto& f = Access::fields(state);
    const auto selection = state.selection();
    if (!selection) return {};
    switch (command) {
    case HexCommand::export_selection: return ExportRequest{{*selection}, export_name(data, *selection)};
    case HexCommand::bookmark_selection:
        return BookmarkRequest{BookmarkRequest::Operation::add, 0,
            {*selection, message("Bookmark") + " " + std::to_string(data.case_file.bookmarks.size() + 1), {}}};
    case HexCommand::analyze_selection:
        f.scope_selection = true;
        cyui::notify(message("Analyses now use the selection.").c_str(), cyui::Tone::info);
        return {};
    case HexCommand::find_selection: {
        try {
            const auto bytes = read_bytes(*data.source, *selection, 64);
            std::string pattern;
            char pair[4];
            for (const auto byte : bytes) {
                std::snprintf(pair, sizeof(pair), pattern.empty() ? "%02X" : " %02X", static_cast<unsigned>(byte));
                pattern += pair;
            }
            f.pattern.fill(0);
            std::copy_n(pattern.begin(), std::min(pattern.size(), f.pattern.size() - 1), f.pattern.begin());
            f.pattern_mode = 0;
            f.page = Page::hex;
            return HexSearchRequest{data.source->extent(), parse_hex_pattern(pattern)};
        } catch (const std::exception& error) {
            f.pattern_error = error.what();
        }
        return {};
    }
    case HexCommand::none: break;
    }
    return {};
}

} // namespace detail

namespace {

bool has_hex_pane(Page page) {
    return page != Page::overview && page != Page::hex && page != Page::bit_planes;
}

// The result page on top, the hex view below it, with a draggable seam.
Request split_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal,
    Request (*draw_page)(WorkspaceState&, const WorkspaceData&, std::optional<Range>&)) {
    auto& f = Access::fields(state);
    const auto avail = ImGui::GetContentRegionAvail();
    const auto seam = cyui::dp(8.0f);
    const auto minimum = cyui::dp(140.0f);
    const bool split = avail.y > 2 * minimum + seam;
    const auto top = split ? std::clamp(avail.y * f.split, minimum, avail.y - minimum - seam) : avail.y;
    Request request;
    if (ImGui::BeginChild("results", ImVec2(0, top), ImGuiChildFlags_None)) request = draw_page(state, data, reveal);
    ImGui::EndChild();
    if (!split) return request;
    ImGui::InvisibleButton("##seam", ImVec2(avail.x, seam));
    const auto& p = cyui::palette();
    const auto hovered = ImGui::IsItemHovered() || ImGui::IsItemActive();
    if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    if (ImGui::IsItemActive()) f.split = std::clamp((top + ImGui::GetIO().MouseDelta.y) / avail.y, 0.15f, 0.85f);
    const auto min = ImGui::GetItemRectMin();
    const auto max = ImGui::GetItemRectMax();
    const auto y = (min.y + max.y) * 0.5f;
    ImGui::GetWindowDrawList()->AddLine(ImVec2(min.x, y), ImVec2(max.x, y), hovered ? p.accent : p.line,
        hovered ? cyui::dp(2.0f) : cyui::dp(1.0f));
    const auto marks = highlights(data);
    const auto command = draw_hex_view("pane", f.hex, *data.source, marks);
    if (auto extra = handle(command, state, data); !std::holds_alternative<std::monostate>(extra)) request = std::move(extra);
    return request;
}

Request draw_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal) {
    auto& f = Access::fields(state);
    switch (f.page) {
    case Page::overview: return overview_page(state, data);
    case Page::hex: {
        auto request = hex_page(state, data);
        return request;
    }
    case Page::artifacts: return split_page(state, data, reveal, artifacts_page);
    case Page::strings: return split_page(state, data, reveal, strings_page);
    case Page::entropy: return split_page(state, data, reveal, entropy_page);
    case Page::executable: return split_page(state, data, reveal, executable_page);
    case Page::disassembly: return split_page(state, data, reveal, disassembly_page);
    case Page::compare: return split_page(state, data, reveal, compare_page);
    case Page::bit_planes: return bit_planes_page(state, data);
    case Page::carving: return split_page(state, data, reveal, carving_page);
    case Page::case_file: return split_page(state, data, reveal, case_page);
    case Page::rules: return split_page(state, data, reveal, rules_page);
    case Page::volumes: return split_page(state, data, reveal, volumes_page);
    }
    return {};
}

void reset_for_source(WorkspaceState& state, const ByteSource* source) {
    auto& f = Access::fields(state);
    // Presentation preferences survive a new file; everything tied to the bytes does not.
    const auto byte_order = f.byte_order;
    const auto encoding = f.text_encoding;
    const auto inspector_open = f.inspector_open;
    const auto split = f.split;
    auto rules_text = std::move(f.rules_text);
    auto rules_name = std::move(f.rules_name);
    const auto rules_initialized = f.rules_initialized;
    const auto had_source = f.source != nullptr;
    const auto page = f.page;
    state = WorkspaceState{};
    auto& next = Access::fields(state);
    next.source = source;
    next.byte_order = byte_order;
    next.text_encoding = encoding;
    next.inspector_open = inspector_open;
    next.split = split;
    next.rules_text = std::move(rules_text);
    next.rules_name = std::move(rules_name);
    next.rules_initialized = rules_initialized;
    next.page = had_source ? Page::overview : page;
}

void page_shortcuts(WorkspaceState& state) {
    constexpr ImGuiKey keys[]{ImGuiKey_1, ImGuiKey_2, ImGuiKey_3, ImGuiKey_4, ImGuiKey_5, ImGuiKey_6, ImGuiKey_7,
        ImGuiKey_8, ImGuiKey_9, ImGuiKey_0};
    for (std::size_t i = 0; i < std::size(keys); ++i) {
        if (ImGui::Shortcut(ImGuiMod_Ctrl | keys[i], ImGuiInputFlags_RouteGlobal)) state.show(pages[i].page);
    }
}

} // namespace

const char* page_title(Page page) {
    static thread_local std::string title;
    for (const auto& info : pages) {
        if (info.page == page) {
            title = message(info.title);
            return title.c_str();
        }
    }
    return "";
}

void WorkspaceState::reveal(Range range) noexcept {
    f_.hex.select(range);
    if (!has_hex_pane(f_.page)) f_.page = Page::hex;
}

void WorkspaceState::set_rules(std::string text, std::string name) {
    f_.rules_text = std::move(text);
    f_.rules_name = std::move(name);
    f_.rules_initialized = true;
    f_.page = Page::rules;
}

void WorkspaceState::focus_offset() noexcept {
    f_.page = Page::hex;
    f_.focus_offset = true;
}

void WorkspaceState::focus_search() noexcept {
    f_.page = Page::hex;
    f_.focus_search = true;
}

bool draw_navigation(WorkspaceState& state, const WorkspaceData& data, bool highlight) {
    auto& f = Access::fields(state);
    bool chosen = false;
    const char* group = nullptr;
    const cyui::ScopedDisabled disabled(data.source == nullptr);
    for (std::size_t i = 0; i < pages.size(); ++i) {
        const auto& info = pages[i];
        if (!group || std::string_view(group) != info.group) {
            group = info.group;
            cyui::sidebarGroup(message(group).c_str());
        }
        const auto badge = page_badge(info.page, data);
        const auto title = message(info.title);
        if (cyui::sidebarItem(info.icon, (title + "##page").c_str(), highlight && f.page == info.page,
                badge.empty() ? nullptr : badge.c_str())) {
            f.page = info.page;
            chosen = true;
        }
        if (i < 10) {
            char shortcut[16];
            std::snprintf(shortcut, sizeof(shortcut), "Ctrl+%zu", (i + 1) % 10);
            cyui::tooltip((title + "  (" + shortcut + ")").c_str());
        }
    }
    return chosen;
}

Request draw_workspace(const char* id, WorkspaceState& state, const WorkspaceData& data, WorkspaceLayout layout) {
    const cyui::ScopedID scope(id);
    auto& f = Access::fields(state);
    if (f.source != data.source) reset_for_source(state, data.source);

    if (!data.source) {
        if (!data.error.empty()) cyui::callout(cyui::Tone::error, std::string(data.error).c_str());
        if (empty_page(cyui::icon::openFile, "No evidence open",
                "Open a file or drop it on the window to identify it, inspect its bytes and recover embedded artifacts.",
                "Open file…")) {
            return HostAction::open_source;
        }
        return {};
    }
    page_shortcuts(state);

    const auto avail = ImGui::GetContentRegionAvail();
    const auto nav_width = layout.navigation ? cyui::dp(200.0f) : 0.0f;
    const bool inspector = layout.inspector && f.inspector_open && avail.x - nav_width > cyui::dp(760.0f);
    const auto inspector_width = inspector ? std::clamp(avail.x * 0.24f, cyui::dp(270.0f), cyui::dp(360.0f)) : 0.0f;
    const auto& p = cyui::palette();
    const cyui::ScopedVar spacing(ImGuiStyleVar_ItemSpacing, ImVec2(0, ImGui::GetStyle().ItemSpacing.y));

    if (layout.navigation) {
        const cyui::ScopedColor ground(ImGuiCol_ChildBg, p.bg0);
        const cyui::ScopedVar padding(ImGuiStyleVar_WindowPadding, cyui::dp(8.0f, 10.0f));
        if (ImGui::BeginChild("navigation", ImVec2(nav_width, 0), ImGuiChildFlags_AlwaysUseWindowPadding)) {
            draw_navigation(state, data);
        }
        ImGui::EndChild();
        ImGui::SameLine();
    }

    Request request;
    std::optional<Range> reveal;
    {
        const cyui::ScopedVar padding(ImGuiStyleVar_WindowPadding, cyui::dp(16.0f, 12.0f));
        const cyui::ScopedVar inner(ImGuiStyleVar_ItemSpacing, cyui::dp(8.0f, 6.0f));
        const auto width = avail.x - nav_width - inspector_width;
        if (ImGui::BeginChild("page", ImVec2(width, 0), ImGuiChildFlags_AlwaysUseWindowPadding,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            if (!data.error.empty()) cyui::callout(cyui::Tone::error, std::string(data.error).c_str());
            request = draw_page(state, data, reveal);
        }
        ImGui::EndChild();
    }
    if (inspector) {
        ImGui::SameLine();
        const cyui::ScopedColor ground(ImGuiCol_ChildBg, p.bg1);
        const cyui::ScopedVar padding(ImGuiStyleVar_WindowPadding, cyui::dp(12.0f, 12.0f));
        const cyui::ScopedVar inner(ImGuiStyleVar_ItemSpacing, cyui::dp(8.0f, 6.0f));
        if (ImGui::BeginChild("inspector", ImVec2(inspector_width, 0), ImGuiChildFlags_AlwaysUseWindowPadding)) {
            auto extra = detail::inspector(state, data);
            if (!std::holds_alternative<std::monostate>(extra)) request = std::move(extra);
        }
        ImGui::EndChild();
        const auto min = ImGui::GetItemRectMin();
        ImGui::GetWindowDrawList()->AddLine(min, ImVec2(min.x, ImGui::GetItemRectMax().y), p.lineStrong);
    }

    const auto extent = data.source->extent();
    if (reveal && extent.length != 0) {
        auto range = *reveal;
        // An insertion at EOF reveals the last byte of the primary source.
        if (range.offset >= extent.length) range = Range{extent.length - 1, 1};
        range.length = std::min(range.length, extent.length - range.offset);
        state.reveal(range);
    }
    return request;
}

} // namespace cybinarylab::ui
