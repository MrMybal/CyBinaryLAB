#include <cybinarylab/ui/workspace.hpp>
#include <cyui/Core.h>

#include <algorithm>
#include <iostream>
#include <limits>
#include <string>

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
        check(extent().contains({offset, target.size()}), "Read outside source");
        last_read = {offset, target.size()};
        largest_read = std::max<Offset>(largest_read, target.size());
        ++reads;
        std::ranges::fill(target, 0x41);
    }

    mutable Range last_read;
    mutable Offset largest_read{};
    mutable int reads{};
};

Request draw(WorkspaceState& state, const WorkspaceData& data, float width = 1280, WorkspaceLayout layout = {}) {
    ImGui::NewFrame();
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize({width, 800});
    ImGui::Begin("Host");
    auto request = draw_workspace("workspace", state, data, layout);
    if (!layout.navigation) (void)draw_navigation(state, data);
    ImGui::End();
    cyui::renderNotifications();
    ImGui::Render();
    check(ImGui::GetDrawData() && ImGui::GetDrawData()->TotalVtxCount > 0, "Workspace produced no draw data");
    return request;
}

void smoke() {
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1300, 840};
    io.DeltaTime = 1.f / 60;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    cyui::apply();
    cyui::loadFonts();
    register_translations();
    check(cyui::setLocale("fr") && cyui::tr("cybinarylab.ui.Bytes") == "Octets", "French catalog is active");
    check(std::string(page_title(Page::strings)) == "Chaînes", "Page titles are translated");

    WorkspaceState state;
    check(std::holds_alternative<std::monostate>(draw(state, {})), "An empty workspace asks for nothing by itself");

    SparseSource source;
    const ScanResult scan{{{"Example", sample.offset, sample, Verification::structure, sample, {"bin"}, ""}}, true};
    const auto annotations = std::array{HexAnnotation{sample, AnnotationKind::artifact, "Evidence",
        {HexAnnotation{{sample.offset, 1}, AnnotationKind::field, "Field", {}, {}}}, {}}};
    const StringResult strings{{{sample, "http://example.test/path"}, {{0, 8}, "C:\\Windows\\notepad.exe"}}, true};
    const std::vector<EntropyPoint> points{{{0, 1ull << 43}, 2.5}, {{1ull << 43, (1ull << 43) + 300}, 7.9}};
    const DiffResult diff{{{DiffKind::replacement, sample, {8, 3}}}, true};
    const HexSearchResult hits{{sample, {sample.offset + 40, 3}}, false};
    const ExecutableInfo executable{ExecutableFormat::elf, sample, false,
        {{sample, "x86-64", 62, 0, 64, false, 0x400000, 0x400020,
          {{".text", {}, sample, Range{0x400020, sample.length}, 4, true}}}}};
    const DisassemblyResult instructions{sample, {{{sample.offset, 1}, 0x400020, {0xc3}, "ret", ""}},
        DisassemblyStop::instruction_limit, sample.offset + 1};
    const FragmentSearch fragments{{{FragmentFormat::png, FragmentVerification::checksums, 3,
        {{{0, 3}, sample}}, std::string(64, 'a')}}, 10, 1024, true};
    const SteganalysisReport bits{"R", 0, {10, 12, 9, 0.99, 1.5, 4}, RsStatistics{10, 4, 2, 5, 1}};
    const std::array identity{Detection{"PNG", 0, {0, 8}, Verification::structure, Range{0, 64}, {"png"}, ""}};
    const MemorySource peer(std::span<const std::uint8_t>{});

    ZipInfo zip;
    zip.bytes = sample;
    zip.entries.push_back({"docs/report.txt", sample, sample, 42, 0x1234abcd, 8, 0, false, sample});
    PdfInfo pdf{"1.7", false, {{"key", "invoice.pdf", "application/pdf", 1024, 7, 0}}};
    PartitionTable partitions{PartitionScheme::mbr, 512, {}, {{1, {0, 4096}, 1, 8, "0x0C", "FAT32", {}, true, false, false}}};
    FatVolume volume;
    volume.kind = "FAT32";
    volume.entries.push_back({"/notes.txt", "notes.txt", false, true, 0x20, 5, 3, 0x5a2b6000, 0, {{8, 5}}, false});
    const RuleScanResult rules{{{"demo", {"tag"}, {}, {{"$a", sample}}}}, true};
    const JpegReport jpeg{8, 8, false, {1}, {std::array<JpegCoefficientStatistics, 64>{}}};
    const std::array indicators{Finding{FindingKind::observation, "wx-section", "Section .text is writable", sample, 0.6}};
    const std::array bookmarks{Bookmark{sample, "Header", "Looks altered"}};
    const std::array journal{JournalEntry{"2026-11-23 10:00:00 UTC", "Evidence opened", "sample"}};
    const std::array pronom{PronomFormat{"fmt/11", "Portable Network Graphics", "1.0", "image/png", {"png"}, true, false}};

    WorkspaceData data{};
    data.source = &source;
    data.archive = &zip;
    data.pdf = &pdf;
    data.partitions = &partitions;
    data.partitions_scanned = true;
    data.volume = &volume;
    data.rule_matches = &rules;
    data.jpeg = &jpeg;
    data.indicators = indicators;
    data.pronom = pronom;
    data.md5 = "d41d8cd98f00b204e9800998ecf8427e";
    data.sha1 = "da39a3ee5e6b4b0d3255bfef95601890afd80709";
    data.case_file = {"2026-0042", "Analyst", "Notes", "2026-11-23", bookmarks, journal};
    data.source_name = "evidence.txt";
    data.identity = identity;
    data.sha256 = "abc";
    data.search = &hits;
    data.signatures = &scan;
    data.annotations = annotations;
    data.strings = &strings;
    data.entropy = &points;
    data.diff = &diff;
    data.comparison = &peer;
    data.comparison_name = "other.bin";
    data.comparison_available = true;
    data.executable = &executable;
    data.disassembly.result = &instructions;
    data.fragments = &fragments;
    data.steganalysis = &bits;

    (void)draw(state, data);
    state.reveal(sample);
    check(state.page() == Page::hex, "Revealing from the overview opens the hex page");
    for (int frame = 0; frame < 3; ++frame) (void)draw(state, data);
    check(state.selection() == sample, "The revealed range is selected");
    const auto reads = source.reads;
    check(reads >= 1 && source.largest_read <= 4096, "The hex view only reads the visible rows of a huge source");
    check(source.last_read.offset <= sample.offset && source.last_read.offset + source.last_read.length >= sample.offset,
        "The hex view scrolled to the selection");
    (void)draw(state, data);
    check(source.reads == reads, "Unchanged frames do not read again");

    state.reveal({extent_size - 2, std::numeric_limits<Offset>::max()});
    (void)draw(state, data);
    check(state.selection() == Range{extent_size - 2, 2}, "A selection reaching past EOF is clipped before drawing");
    state.reveal(sample);

    // Every page, in both languages, wide and narrow, with and without the inspector.
    for (const auto* locale : {"fr", "en"}) {
        check(cyui::setLocale(locale), "Locale is available");
        for (std::size_t page = 0; page < page_count; ++page) {
            state.show(static_cast<Page>(page));
            (void)draw(state, data);
            (void)draw(state, data, 420, {.navigation = false, .inspector = true});
        }
    }
    check(state.selection() == sample, "Pages and languages keep the selection");

    data.busy = true;
    data.activity = "Running";
    data.queued = 2;
    for (std::size_t page = 0; page < page_count; ++page) {
        state.show(static_cast<Page>(page));
        (void)draw(state, data);
    }

    const Bytes replacement{0x11, 0x22};
    const MemorySource other(replacement);
    data = {};
    data.source = &other;
    (void)draw(state, data);
    check(!state.selection() && state.page() == Page::overview, "A new source resets the selection and shows the overview");
    state.reveal({1, 1});
    (void)draw(state, data);
    state.forget_source();
    (void)draw(state, data);
    check(!state.selection(), "forget_source resets a source kept at the same address");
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
