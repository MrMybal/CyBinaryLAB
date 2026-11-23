#pragma once

#include <cybinarylab/disassembly.hpp>
#include <cybinarylab/hex.hpp>
#include <cybinarylab/jpeg.hpp>
#include <cybinarylab/models.hpp>
#include <cybinarylab/pdf.hpp>
#include <cybinarylab/pronom.hpp>
#include <cybinarylab/rules.hpp>
#include <cybinarylab/steganalysis.hpp>
#include <cybinarylab/volumes.hpp>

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
enum class HexMark { search, artifact, difference, bookmark };

struct HexHighlight {
    Range bytes;
    HexMark kind{};
};

// What the person asked for from the hex view's context menu.
enum class HexCommand { none, export_selection, find_selection, analyze_selection, bookmark_selection };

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

// full queues digests, partitions, signatures, triage and (when available) executable inspection.
// hash computes MD5, SHA-1 and SHA-256 of the range; partitions reads an MBR or GPT.
enum class AnalysisKind { signatures, triage, executable, compare, full, hash, partitions };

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

// Save bytes to a file the host chooses: the extents are concatenated in order. With
// zip_entry, the host decompresses and CRC-checks that member instead; with pdf_attachment,
// it extracts that embedded file of the PDF in `container`.
struct ExportRequest {
    std::vector<Range> extents;
    std::string suggested_name;
    std::optional<ZipEntry> zip_entry;
    std::string pdf_attachment;
    Range container;
};

// List the members of the ZIP archive that starts at range.offset.
struct ArchiveRequest {
    Range range;
};

// List the embedded files of the PDF document in range.
struct PdfRequest {
    Range range;
};

// Walk the FAT file system whose boot sector starts at range.offset.
struct VolumeRequest {
    Range range;
};

// Run YARA-subset rules (see cybinarylab/rules.hpp) over range.
struct RulesRequest {
    Range range;
    std::string source;
    std::string name;
};

// JPEG DCT coefficient statistics of the image in range.
struct JpegRequest {
    Range range;
};

// An analyst's mark on a byte range, kept with the case.
struct Bookmark {
    Range bytes;
    std::string label;
    std::string note;
};

struct BookmarkRequest {
    enum class Operation { add, update, remove } operation{};
    std::size_t index{}; // For update and remove.
    Bookmark bookmark;
};

// Case details typed in the Case page.
struct CaseRequest {
    std::string case_id;
    std::string examiner;
    std::string notes;
};

enum class HostAction { open_source, open_comparison, close_comparison, export_report, load_rules };

using Request = std::variant<std::monostate, AnalyzeRequest, HexSearchRequest, DisassembleRequest,
    BitPlaneRequest, CarveRequest, ExportRequest, HostAction, ArchiveRequest, PdfRequest, VolumeRequest,
    RulesRequest, JpegRequest, BookmarkRequest, CaseRequest>;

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

struct JpegReport {
    std::uint32_t width{};
    std::uint32_t height{};
    bool progressive{};
    std::vector<int> component_ids;
    std::vector<std::array<JpegCoefficientStatistics, 64>> statistics; // One per component.
};

struct JournalEntry {
    std::string time;   // UTC, ISO 8601.
    std::string action;
    std::string detail;
};

struct CaseData {
    std::string_view case_id;
    std::string_view examiner;
    std::string_view notes;
    std::string_view opened;              // When the evidence was first opened in this case.
    std::span<const Bookmark> bookmarks;
    std::span<const JournalEntry> journal;
};

struct WorkspaceData {
    const ByteSource* source{};
    std::string_view source_name;               // Display name of the primary evidence.
    std::span<const Detection> identity;        // Formats recognized at the start of the source.
    std::string_view sha256;                    // Empty until computed.
    std::string_view md5;
    std::string_view sha1;
    std::span<const PronomFormat> pronom;       // PRONOM formats matching the identified format.
    const HexSearchResult* search{};
    const ScanResult* signatures{};
    std::span<const HexAnnotation> annotations;
    const FragmentSearch* fragments{};
    const std::vector<EntropyPoint>* entropy{};
    const StringResult* strings{};
    const SteganalysisReport* steganalysis{};
    const ExecutableInfo* executable{};
    std::string_view executable_note;           // Why there is no executable metadata, when known.
    std::span<const Finding> indicators;        // assess_executable results.
    const ZipInfo* archive{};                   // Members of the ZIP opened from Artifacts.
    const PdfInfo* pdf{};
    Range pdf_range;
    const PartitionTable* partitions{};
    bool partitions_scanned{};                  // True once inspect_partitions ran, even with no table.
    const FatVolume* volume{};
    const RuleScanResult* rule_matches{};
    std::string_view rules_name;
    const JpegReport* jpeg{};
    CaseData case_file;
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

enum class Page {
    overview, hex, case_file, artifacts, strings, entropy, executable, disassembly, rules, volumes, compare,
    bit_planes, carving
};
inline constexpr std::size_t page_count = 13;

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
    // Replaces the rule text of the Rules page, for example with a file the host loaded.
    void set_rules(std::string text, std::string name);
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
        // Archive, PDF, volume and rules.
        int artifact_tab{};
        bool artifact_tab_request{};
        std::array<char, 128> volume_filter{};
        bool deleted_only{};
        std::string rules_text;
        std::string rules_name;
        bool rules_initialized{};
        int indicator_tab{};
        int jpeg_component{};
        // Case.
        std::optional<std::size_t> bookmark;
        std::size_t bookmark_seen{~std::size_t{0}};
        std::string bookmark_label;
        std::string bookmark_note;
        std::string case_id;
        std::string examiner;
        std::string notes;
        bool case_loaded{};
        int case_tab{};
        std::string case_seen;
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
