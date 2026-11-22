#include <cybinarylab/ui/workspace.hpp>
#include <cyui/Core.h>

#include <imgui_internal.h>

#include <algorithm>
#include <iostream>

namespace {

using namespace cybinarylab;
using namespace cybinarylab::ui;

constexpr Offset extent_size = (1ull << 44) + 300;
constexpr Range sample{(1ull << 44) + 15, 3};

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

class SparseSource final : public ByteSource {
public:
    Offset size() const noexcept override { return extent_size; }
    void read(Offset offset, std::span<std::uint8_t> target) const override {
        check(extent().contains({offset, target.size()}), "Hex window read outside source");
        last_read = {offset, target.size()};
        ++reads;
        std::ranges::fill(target, 0x41);
    }

    mutable Range last_read;
    mutable int reads{};
};

std::string label(const char* name) {
    return cyui::trLabel((std::string("cybinarylab.ui.") + name).c_str(), name);
}

// Select by widget ID to keep the smoke test independent of theme, DPI and font widths.
void select_tab(const char* name, const char* click) {
    const cyui::ScopedID workspace("workspace");
    auto* bar = GImGui->TabBars.GetByKey(ImGui::GetID("analysis tabs"));
    check(bar != nullptr, "Expected workspace tab bar");
    ImGui::PushOverrideID(bar->ID);
    const auto id = ImGui::GetID(label(name).c_str());
    check(ImGui::TabBarFindTabByID(bar, id) != nullptr, "Expected workspace tab");
    bar->NextSelectedTabId = id;
    if (click) {
        ImGui::PushOverrideID(id);
        GImGui->NavActivateId = ImGui::GetID(label(click).c_str());
        GImGui->NavActivateDownId = GImGui->NavActivateId;
        ImGui::PopID();
    }
    ImGui::PopID();
}

Request draw(WorkspaceState& state, const WorkspaceData& data, const char* tab = nullptr, const char* click = nullptr,
    float width = 1000) {
    ImGui::NewFrame();
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize({width, 800});
    ImGui::Begin("Host");
    if (tab) select_tab(tab, click);
    auto request = draw_workspace("workspace", state, data);
    ImGui::End();
    ImGui::Render();
    check(ImGui::GetDrawData() && ImGui::GetDrawData()->TotalVtxCount > 0, "Workspace produced no draw data");
    return request;
}

void smoke() {
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1024, 840};
    io.DeltaTime = 1.f / 60;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    cyui::apply();
    cyui::loadFonts();
    register_translations();
    check(cyui::setLocale("fr") && cyui::tr("cybinarylab.ui.Bytes") == "Octets", "French catalog is active");

    SparseSource source;
    WorkspaceState state;
    (void)draw(state, {});
    state.reveal(sample);
    const ScanResult scan{{{"Example", sample.offset, sample, Verification::structure, sample, {}, ""}}, true};
    const auto annotations = std::array{HexAnnotation{sample, AnnotationKind::note, "Evidence", {}, {}}};
    const StringResult strings{{{sample, "ABC"}}, true};
    const std::vector<EntropyPoint> points{{sample, 2.5}};
    const DiffResult diff{{{DiffKind::replacement, sample, {8, 3}}}, true};
    const ExecutableInfo executable{ExecutableFormat::elf, sample, false,
        {{sample, "x86-64", 62, 0, 64, false, 0x400000, 0x400020,
          {{".text", {}, sample, Range{0x400020, sample.length}, 4, true}}}}};
    const DisassemblyResult instructions{sample, {{{sample.offset, 1}, 0x400020, {0xc3}, "ret", ""}},
        DisassemblyStop::instruction_limit, sample.offset + 1};
    WorkspaceData data{};
    data.source = &source;
    data.signatures = &scan;
    data.annotations = annotations;
    data.strings = &strings;
    data.entropy = &points;
    data.diff = &diff;
    data.comparison_available = true;
    data.executable = &executable;
    data.disassembly.result = &instructions;

    (void)draw(state, data, nullptr, nullptr, 320);
    (void)draw(state, data);
    check(state.selection() == sample && source.reads == 1 && source.last_read == Range{1ull << 44, 263},
        "Selection in a large source only reads one bounded page across repeated frames");
    const auto scan_request = draw(state, data, "Artifacts", "Scan for files");
    const auto scan_action = std::get_if<AnalyzeRequest>(&scan_request);
    check(scan_action && scan_action->kind == AnalysisKind::signatures && scan_action->range == source.extent(),
        "Scan button returns work to the host");
    (void)draw(state, data, "Triage");
    (void)draw(state, data, "Executable");
    (void)draw(state, data, "Disassembly");
    if (capstone_available()) {
        const auto page_request = draw(state, data, "Disassembly", "Decode next page");
        const auto page = std::get_if<DisassembleRequest>(&page_request);
        check(page && page->options.range == Range{sample.offset + 1, 2}, "Disassembly resumes at the next offset");
    }
    (void)draw(state, data, "Compare");
    check(source.reads == 1, "Result panels do not read the evidence source");

    data.busy = true;
    check(std::holds_alternative<std::monostate>(draw(state, data, "Artifacts", "Scan for files")),
        "The host can disable requests while an analysis runs");
    check(cyui::setLocale("en"), "English catalog is active");
    data.busy = false;
    (void)draw(state, data, "Hex");
    check(state.selection() == sample, "Tab and selection survive a language switch");
    const Bytes replacement{0x11, 0x22};
    const MemorySource other(replacement);
    data = {};
    data.source = &other;
    (void)draw(state, data);
    check(!state.selection(), "Changing source discards the previous selection");
}

} // namespace

int main() {
    ImGui::CreateContext();
    try {
        smoke();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        ImGui::DestroyContext();
        return 1;
    }
    ImGui::DestroyContext();
}
