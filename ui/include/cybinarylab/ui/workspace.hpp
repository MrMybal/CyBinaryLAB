#pragma once

#include <cybinarylab/disassembly.hpp>
#include <cybinarylab/hex.hpp>
#include <cybinarylab/steganalysis.hpp>

#include <array>
#include <span>
#include <string_view>
#include <variant>

namespace cybinarylab::ui {

// Register once during application initialization, before concurrent drawing.
void register_translations();

class HexViewState {
public:
    [[nodiscard]] std::optional<Range> selection() const noexcept { return selection_; }
    void select(Range range) noexcept;
    void clear_selection() noexcept { selection_.reset(); }

private:
    friend void draw_hex_view(const char*, HexViewState&, const ByteSource&);
    std::optional<Range> selection_;
    Offset page_{};
    const ByteSource* cached_source_{};
    Range cached_range_;
    Bytes cached_bytes_;
    std::string read_error_;
    bool invalid_offset_{};
    std::array<char, 32> offset_input_{};
    int width_index_{};
    int byte_order_{};
};

// Call inside an active ImGui window. Reads one page of bytes when navigation changes.
void draw_hex_view(const char* id, HexViewState& state, const ByteSource& source);

// These views borrow results for this draw and return a range to reveal in a hex view.
[[nodiscard]] std::optional<Range> draw_disassembly_view(const char* id, const DisassemblyResult& result);
[[nodiscard]] std::optional<Range> draw_diff_view(const char* id, const DiffResult& result);

enum class AnalysisKind { signatures, triage, executable, compare };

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

using Request = std::variant<std::monostate, AnalyzeRequest, HexSearchRequest, DisassembleRequest>;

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
    const HexSearchResult* search{};
    const ScanResult* signatures{};
    std::span<const HexAnnotation> annotations;
    const FragmentSearch* fragments{};
    const std::vector<EntropyPoint>* entropy{};
    const StringResult* strings{};
    const SteganalysisReport* steganalysis{};
    const ExecutableInfo* executable{};
    DisassemblyPage disassembly;
    const DiffResult* diff{};
    std::string_view error;
    bool comparison_available{};
    bool busy{};
};

[[nodiscard]] std::optional<Range> draw_artifacts_view(const char* id, const WorkspaceData& data);
[[nodiscard]] std::optional<Range> draw_triage_view(const char* id, const WorkspaceData& data);
[[nodiscard]] std::optional<Range> draw_executable_view(const char* id, const ExecutableInfo& executable,
    std::size_t& image_index, std::size_t& section_index);

class WorkspaceState {
public:
    [[nodiscard]] std::optional<Range> selection() const noexcept { return hex_.selection(); }
    void reveal(Range range) noexcept;

private:
    friend Request draw_workspace(const char*, WorkspaceState&, const WorkspaceData&);
    const ByteSource* source_{};
    HexViewState hex_;
    std::array<char, 256> pattern_{};
    std::string pattern_error_;
    std::size_t image_index_{};
    std::size_t section_index_{};
    int arm_mode_{};
    bool activate_hex_{};
    bool analyze_selection_{};
};

// Draws into the host's current window. Run returned requests outside the draw loop and
// publish the resulting immutable snapshots for the same source. Use one state per panel.
[[nodiscard]] Request draw_workspace(const char* id, WorkspaceState& state, const WorkspaceData& data);

} // namespace cybinarylab::ui
