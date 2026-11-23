#pragma once

#include <cybinarylab/disassembly.hpp>
#include <cybinarylab/hex.hpp>
#include <cybinarylab/steganalysis.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace cybinarylab::ui {

namespace detail {
struct Access;
}

// Register once during application initialization, before concurrent drawing.
void register_translations();

// ---- Hex view ------------------------------------------------------------------------------

// Ranges painted behind the bytes. Colours come from the CyUI palette.
enum class HexMark { search, artifact, difference };

struct HexHighlight {
    Range bytes;
    HexMark kind{};
};

// What the person asked for from the hex view's context menu.
enum class HexCommand { none, export_selection, find_selection, analyze_selection };

class HexViewState {
public:
    [[nodiscard]] std::optional<Range> selection() const noexcept { return f_.selection; }
    // The byte under the pointer during the last draw.
    [[nodiscard]] std::optional<Offset> hovered() const noexcept { return f_.hovered; }
    // Selects the range and scrolls it into view.
    void select(Range range) noexcept;
    void clear_selection() noexcept;

private:
    friend struct detail::Access;
    struct Fields {
        std::optional<Range> selection;
        std::optional<Offset> hovered;
        Offset anchor{};
        Offset top{}; // First byte of the first visible row.
        bool dragging{};
        bool dragging_scrollbar{};
        float scrollbar_grab{};
        bool scroll_to_selection{};
        const ByteSource* cached_source{};
        Offset cached_size{};
        Range cached_range;
        Bytes cached_bytes;
        std::string read_error;
    } f_;
};

// Call inside an active ImGui window. A virtual, scrollable view of the whole source: it only
// reads the visible rows, so sources of any size stay cheap. height 0 fills the region.
HexCommand draw_hex_view(const char* id, HexViewState& state, const ByteSource& source,
    std::span<const HexHighlight> highlights = {}, float height = 0.0f);

// These views borrow results for this draw and return a range to reveal in a hex view.
[[nodiscard]] std::optional<Range> draw_disassembly_view(const char* id, const DisassemblyResult& result);
[[nodiscard]] std::optional<Range> draw_diff_view(const char* id, const DiffResult& result);

// ---- Requests returned to the host -------------------------------------------------------------

// full queues hash, signatures, triage and (when available) executable inspection.
enum class AnalysisKind { signatures, triage, executable, compare, full, hash };

struct AnalyzeRequest {
    AnalysisKind kind;
    Range range; // Primary source coordinates. The host owns the comparison source and its range.
};

struct HexSearchRequest {
    Range range;
    HexPattern pattern;
};

struct DisassembleRequest {
    std::size_t image_index{};
    std::size_t section_index{};
    DisassemblyOptions options;
};

// Bit-plane statistics of decoded image or audio samples.
struct BitPlaneRequest {
    Range range;
    std::uint32_t channel{};
    std::uint8_t bit{};
};

// Fragmented carving: the first block of the area must hold a supported header.
struct CarveRequest {
    Range area;
    Offset block_size{512};
};

// Save bytes to a file the host chooses: the extents are concatenated in order.
struct ExportRequest {
    std::vector<Range> extents;
    std::string suggested_name;
};

enum class HostAction { open_source, open_comparison, close_comparison };

using Request = std::variant<std::monostate, AnalyzeRequest, HexSearchRequest, DisassembleRequest,
    BitPlaneRequest, CarveRequest, ExportRequest, HostAction>;

// ---- Data the host publishes -----------------------------------------------------------------

struct DisassemblyPage {
    std::size_t image_index{};
    std::size_t section_index{};
    ArmMode arm_mode{};
    const DisassemblyResult* result{};
};

struct SteganalysisReport {
    std::string_view channel;
    std::uint8_t bit{};
    BitStatistics bits;
    std::optional<RsStatistics> rs;
};

struct WorkspaceData {
    const ByteSource* source{};
    std::string_view source_name;               // Display name of the primary evidence.
    std::span<const Detection> identity;        // Formats recognized at the start of the source.
    std::string_view sha256;                    // Empty until computed.
    const HexSearchResult* search{};
    const ScanResult* signatures{};
    std::span<const HexAnnotation> annotations;
    const FragmentSearch* fragments{};
    const std::vector<EntropyPoint>* entropy{};
    const StringResult* strings{};
    const SteganalysisReport* steganalysis{};
    const ExecutableInfo* executable{};
    std::string_view executable_note;           // Why there is no executable metadata, when known.
    DisassemblyPage disassembly;
    const DiffResult* diff{};
    const ByteSource* comparison{};
    std::string_view comparison_name;
    std::string_view error;
    std::string_view activity;                  // Label of the running analysis.
    std::size_t queued{};                       // Analyses waiting after the running one.
    bool comparison_available{};
    bool busy{};
};

// ---- Workspace -------------------------------------------------------------------------------

enum class Page { overview, hex, artifacts, strings, entropy, executable, disassembly, compare, bit_planes, carving };
inline constexpr std::size_t page_count = 10;

[[nodiscard]] const char* page_title(Page page); // Translated.

class WorkspaceState {
public:
    [[nodiscard]] std::optional<Range> selection() const noexcept { return f_.hex.selection(); }
    [[nodiscard]] std::optional<Offset> hovered() const noexcept { return f_.hex.hovered(); }
    [[nodiscard]] Page page() const noexcept { return f_.page; }
    void show(Page page) noexcept { f_.page = page; }
    // Selects the range and shows it in the hex page.
    void reveal(Range range) noexcept;
    // Analyses run on the selection instead of the whole source.
    [[nodiscard]] bool scoped() const noexcept { return f_.scope_selection; }
    void focus_offset() noexcept;
    void focus_search() noexcept;
    [[nodiscard]] bool inspector_visible() const noexcept { return f_.inspector_open; }
    void show_inspector(bool visible) noexcept { f_.inspector_open = visible; }
    // Forces a reset on the next draw, for hosts that may reuse a source address for new evidence.
    void forget_source() noexcept {
        f_.source = nullptr;
        f_.page = Page::overview;
    }

private:
    friend struct detail::Access;
    struct Fields {
        const ByteSource* source{};
        Page page{Page::overview};
        HexViewState hex;
        bool scope_selection{};
        // Hex toolbar.
        std::array<char, 40> offset_input{};
        std::array<char, 256> pattern{};
        int pattern_mode{}; // 0 hex, 1 ASCII, 2 UTF-16LE
        std::string pattern_error;
        bool invalid_offset{};
        bool focus_offset{};
        bool focus_search{};
        std::size_t hit_index{};
        const HexSearchResult* hits_seen{};
        // Filters and selections in result pages.
        std::array<char, 128> artifact_filter{};
        std::array<char, 128> string_filter{};
        std::array<char, 128> symbol_filter{};
        int min_string_length{4};
        const StringResult* filtered_strings_source{};
        std::string filtered_strings_query;
        int filtered_strings_minimum{};
        std::size_t filtered_strings_count{};
        std::vector<std::size_t> filtered_strings;
        std::size_t image_index{};
        std::size_t section_index{};
        int arm_mode{};
        int executable_tab{};
        std::optional<std::size_t> hunk;
        // Inspector.
        int byte_order{};
        int text_encoding{};
        bool inspector_open{true};
        float split{0.5f}; // Share of a result page above its hex pane.
        const ByteSource* inspected_source{};
        std::optional<Range> inspected;
        Bytes inspected_bytes;
        std::string inspected_error;
        // Comparison preview.
        const ByteSource* preview_source{};
        const ByteSource* preview_peer{};
        std::optional<std::size_t> preview_hunk;
        Bytes preview_left;
        Bytes preview_right;
        // Analysis forms.
        std::uint32_t channel{};
        int bit{};
        Offset carve_offset{};
        Offset carve_length{};
        int carve_block{};
        bool carve_initialized{};
    } f_;
};

struct WorkspaceLayout {
    bool navigation{true}; // A page list on the left. Hosts with a CyUI sidebar call draw_navigation there.
    bool inspector{true};  // The selection inspector on the right.
};

// Draws into the host's current window. Run returned requests outside the draw loop and
// publish the resulting immutable snapshots for the same source. Use one state per panel.
[[nodiscard]] Request draw_workspace(const char* id, WorkspaceState& state, const WorkspaceData& data,
    WorkspaceLayout layout = {});

// The page list, as CyUI sidebar items. Returns true when a page was chosen. With highlight
// false no page is drawn as active (the host shows one of its own pages).
bool draw_navigation(WorkspaceState& state, const WorkspaceData& data, bool highlight = true);

// Panels kept for hosts that compose their own layout.
[[nodiscard]] std::optional<Range> draw_artifacts_view(const char* id, const WorkspaceData& data);
[[nodiscard]] std::optional<Range> draw_triage_view(const char* id, const WorkspaceData& data);
[[nodiscard]] std::optional<Range> draw_executable_view(const char* id, const ExecutableInfo& executable,
    std::size_t& image_index, std::size_t& section_index);

} // namespace cybinarylab::ui
