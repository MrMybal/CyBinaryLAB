#include "detail.hpp"

namespace cybinarylab::ui {
namespace {

using namespace detail;

const char* format_name(ExecutableFormat format) {
    switch (format) {
    case ExecutableFormat::pe: return "PE";
    case ExecutableFormat::elf: return "ELF";
    case ExecutableFormat::macho: return "Mach-O";
    }
    return "?";
}

bool file_code(const ExecutableSection& section) {
    return section.executable && section.file_bytes && section.file_bytes->length != 0;
}

void image_picker(const ExecutableInfo& executable, std::size_t& index, std::size_t& section_index) {
    index = std::min(index, executable.images.size() - 1);
    if (executable.images.size() == 1) return;
    ImGui::SetNextItemWidth(cyui::dp(240));
    if (ImGui::BeginCombo(label("Image").c_str(), executable.images[index].architecture.c_str())) {
        for (std::size_t i = 0; i < executable.images.size(); ++i) {
            const cyui::ScopedID item(&executable.images[i]);
            const auto& image = executable.images[i];
            const auto title = image.architecture + "  " + hex(image.bytes.offset) + "###image";
            if (ImGui::Selectable(title.c_str(), index == i)) {
                index = i;
                section_index = 0;
            }
            if (index == i) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
}

} // namespace

std::optional<Range> draw_executable_view(const char* id, const ExecutableInfo& executable, std::size_t& index,
    std::size_t& section) {
    const cyui::ScopedID scope(id);
    if (executable.images.empty()) {
        dim("No executable images found.");
        return {};
    }
    image_picker(executable, index, section);
    const auto& image = executable.images[index];
    const auto bits = std::to_string(image.bits);
    cyui::sectionTitle((std::string(format_name(executable.format)) + "  /  " + image.architecture + "  /  " + bits + " bits").c_str());
    if (cyui::beginProperties("image details")) {
        cyui::property(message("Image base").c_str());
        text(address(image.image_base));
        cyui::property(message("Entry point").c_str());
        text(address(image.entry_point));
        cyui::endProperties();
    }
    std::optional<Range> navigation;
    if (ImGui::BeginTabBar("executable details")) {
        if (ImGui::BeginTabItem(label("Sections").c_str())) {
            navigation = sections(image, section);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(label("Imports").c_str())) {
            imports(image);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(label("Symbols").c_str())) {
            navigation = symbols(image);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    return navigation;
}

namespace {

Request draw_instructions(const WorkspaceData& data, std::size_t& image_index, std::size_t& section_index,
    int& arm_mode, std::optional<Range> selection, std::optional<Range>& navigation) {
    if (!data.executable || data.executable->images.empty()) {
        cyui::emptyState(message("No executable metadata").c_str(), message("Inspect the file in the Executable tab.").c_str());
        return {};
    }
    const auto& executable = *data.executable;
    image_picker(executable, image_index, section_index);
    const auto& image = executable.images[image_index];
    const auto& sections = image.sections;
    if (section_index >= sections.size() || !file_code(sections[section_index])) {
        const auto first = std::ranges::find_if(sections, file_code);
        if (first == sections.end()) {
            dim("No file-backed executable sections.");
            return {};
        }
        section_index = static_cast<std::size_t>(first - sections.begin());
    }
    ImGui::SetNextItemWidth(cyui::dp(240));
    if (ImGui::BeginCombo(label("Section").c_str(), sections[section_index].name.c_str())) {
        for (std::size_t i = 0; i < sections.size(); ++i) {
            if (!file_code(sections[i])) continue;
            const cyui::ScopedID item(&sections[i]);
            const auto title = sections[i].name + "  " + hex(sections[i].file_bytes->offset) + "###code section";
            if (ImGui::Selectable(title.c_str(), i == section_index)) section_index = i;
            if (i == section_index) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    const auto machine = image.architecture_code;
    const bool arm_pe = executable.format == ExecutableFormat::pe
        && (machine == 0x01c0 || machine == 0x01c2 || machine == 0x01c4);
    const bool arm_non_pe = (executable.format == ExecutableFormat::elf && machine == 40)
        || (executable.format == ExecutableFormat::macho && machine == 12);
    const bool arm = arm_pe || arm_non_pe;
    if (arm) {
        auto choice = arm_non_pe ? std::max(0, arm_mode - 1) : arm_mode;
        const auto automatic = message("Automatic");
        const char* modes[]{automatic.c_str(), "ARM", "Thumb"};
        cyui::combo("arm mode", &choice, modes + (arm_non_pe ? 1 : 0), arm_non_pe ? 2 : 3, cyui::dp(152));
        arm_mode = choice + (arm_non_pe ? 1 : 0);
    }
    const auto mode = arm ? static_cast<ArmMode>(arm_mode) : ArmMode::automatic;
    auto code = *sections[section_index].file_bytes;
    if (const auto memory = sections[section_index].virtual_range; memory && !image.relocatable) {
        code.length = std::min(code.length, memory->length);
    }

    const bool enabled = capstone_available();
    if (!enabled) notice("Capstone is unavailable in this build.", cyui::Tone::info);
    Request request;
    const bool valid_range = !selection || code.contains(*selection);
    if (!valid_range) dim("The selection lies outside this executable section.");
    {
        const cyui::ScopedDisabled disabled(!enabled || data.busy || !valid_range);
        if (cyui::primaryButton(label("Disassemble").c_str())) {
            request = DisassembleRequest{image_index, section_index, {selection, 1ull << 20, 512, mode}};
        }
    }
    const auto& page = data.disassembly;
    if (page.result && page.image_index == image_index && page.section_index == section_index && page.arm_mode == mode) {
        const auto& result = *page.result;
        navigation = draw_disassembly_view("disassembly", result);
        const auto next = result.next_offset;
        if (next && result.reason != DisassemblyStop::undecodable && result.bytes.contains({*next, 1})) {
            const cyui::ScopedDisabled disabled(!enabled || data.busy);
            if (cyui::button(label("Decode next page").c_str())) {
                const auto remaining = result.bytes.length - (*next - result.bytes.offset);
                request = DisassembleRequest{image_index, section_index, {Range{*next, remaining}, 1ull << 20, 512, mode}};
            }
        }
    } else {
        dim("Choose a code section to decode its instructions.");
    }
    return request;
}

bool action_button(const char* key, bool disabled) {
    const cyui::ScopedDisabled lock(disabled);
    return cyui::primaryButton(label(key).c_str());
}

} // namespace

void WorkspaceState::reveal(Range range) noexcept {
    hex_.select(range);
    activate_hex_ = true;
}

Request draw_workspace(const char* id, WorkspaceState& state, const WorkspaceData& data) {
    const cyui::ScopedID scope(id);
    if (state.source_ != data.source) {
        if (state.source_) state = {};
        state.source_ = data.source;
    }
    if (!data.error.empty()) {
        const std::string error(data.error);
        cyui::callout(cyui::Tone::error, error.c_str());
    }
    if (!data.source) {
        cyui::emptyState(message("No source selected").c_str(), message("Open a source in the host application.").c_str());
        return {};
    }
    const auto extent = data.source->extent();
    const auto selection = state.hex_.selection();
    const bool valid_selection = selection && extent.contains(*selection);
    {
        const cyui::ScopedDisabled disabled(!valid_selection);
        ImGui::Checkbox(label("Use selection for analysis").c_str(), &state.analyze_selection_);
    }
    const auto selected = state.analyze_selection_ && valid_selection ? selection : std::nullopt;
    const auto range = selected.value_or(extent);
    const bool can_analyze = !data.busy && extent.length != 0;
    if (data.busy) {
        ImGui::SameLine();
        dim("Analysis in progress");
    } else if (selected) {
        ImGui::SameLine();
        cyui::textDim("%s", range_text(*selected).c_str());
    }

    Request request;
    std::optional<Range> navigation;
    if (!ImGui::BeginTabBar("analysis tabs", ImGuiTabBarFlags_FittingPolicyScroll)) return {};
    const auto hex_flags = state.activate_hex_ ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
    if (ImGui::BeginTabItem(label("Hex").c_str(), nullptr, hex_flags)) {
        state.activate_hex_ = false;
        const auto width = ImGui::GetContentRegionAvail().x;
        cyui::searchField("pattern", state.pattern_.data(), static_cast<int>(state.pattern_.size()),
            message("Hex pattern, e.g. 50 4B ??").c_str(), std::min(width, cyui::dp(255)));
        if (width >= cyui::dp(424)) ImGui::SameLine();
        if (action_button("Find bytes", !can_analyze || state.pattern_.front() == '\0')) {
            state.pattern_error_.clear();
            try {
                request = HexSearchRequest{range, parse_hex_pattern(state.pattern_.data())};
            } catch (const Error& error) {
                state.pattern_error_ = error.what();
            }
        }
        if (!state.pattern_error_.empty()) cyui::callout(cyui::Tone::warning, state.pattern_error_.c_str());
        draw_hex_view("hex", state.hex_, *data.source);
        if (data.search && cyui::beginSection(label("Search results").c_str(), true)) {
            navigation = search_results(*data.search);
            cyui::endSection();
        }
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(label("Artifacts").c_str())) {
        if (action_button("Scan for files", !can_analyze)) request = AnalyzeRequest{AnalysisKind::signatures, range};
        if (!data.signatures && data.annotations.empty() && !data.fragments) dim("Scan for signatures and embedded files.");
        navigation = draw_artifacts_view("artifacts", data);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(label("Triage").c_str())) {
        if (action_button("Analyze entropy and strings", !can_analyze)) request = AnalyzeRequest{AnalysisKind::triage, range};
        if (!data.entropy && !data.strings && !data.steganalysis) dim("Run triage to see entropy windows and strings.");
        navigation = draw_triage_view("triage", data);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(label("Executable").c_str())) {
        const auto available = lief_available();
        if (action_button("Inspect executable", !can_analyze || !available)) request = AnalyzeRequest{AnalysisKind::executable, range};
        if (!available) notice("LIEF is unavailable in this build.", cyui::Tone::info);
        if (data.executable) {
            navigation = draw_executable_view("executable", *data.executable, state.image_index_, state.section_index_);
        } else {
            dim("Inspect a PE, ELF or Mach-O file to see its sections, imports and symbols.");
        }
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(label("Disassembly").c_str())) {
        request = draw_instructions(data, state.image_index_, state.section_index_, state.arm_mode_, selected, navigation);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(label("Compare").c_str())) {
        if (action_button("Compare sources", data.busy || !data.comparison_available)) {
            request = AnalyzeRequest{AnalysisKind::compare, range};
        }
        if (data.diff) navigation = draw_diff_view("diff", *data.diff);
        else if (!data.comparison_available) dim("Choose a comparison source in the host application.");
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();

    if (navigation && extent.contains(*navigation) && extent.length != 0) {
        // An insertion at EOF reveals the last byte of the primary source.
        if (navigation->offset == extent.length) navigation = Range{extent.length - 1, 1};
        state.reveal(*navigation);
    }
    return request;
}

} // namespace cybinarylab::ui
