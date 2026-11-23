#pragma once

#include <cybinarylab/ui/workspace.hpp>
#include <cybinarylab/assessment.hpp>
#include <cybinarylab/hashes.hpp>

#include <deque>
#include <functional>
#include <future>
#include <thread>
#include <utility>

namespace cybinarylab::app {

struct Evidence {
    std::filesystem::path path;
    std::shared_ptr<const FileSource> bytes;
};

class Session {
public:
    // Files up to this size are hashed as soon as they are opened.
    static constexpr Offset automatic_hash_limit = 512ull << 20;

    void open(const std::filesystem::path& path, bool comparison = false);
    void clear_comparison();
    void submit(ui::Request request);
    // Writes the request's extents, in order, to destination (through a staged file).
    void export_to(ui::ExportRequest request, std::filesystem::path destination);
    void cancel() noexcept;
    void poll();
    void report_error(std::string error);

    [[nodiscard]] ui::WorkspaceData view() const;
    [[nodiscard]] const Evidence& source() const noexcept { return source_; }
    [[nodiscard]] const Evidence& comparison() const noexcept { return comparison_; }
    // Changes whenever the primary or the comparison evidence changes.
    [[nodiscard]] std::uint64_t evidence_revision() const noexcept { return evidence_revision_; }
    // Changes only when the primary evidence changes.
    [[nodiscard]] std::uint64_t source_revision() const noexcept { return source_revision_; }
    [[nodiscard]] bool busy() const noexcept { return worker_.has_value(); }
    // English label of the running analysis, empty when idle.
    [[nodiscard]] const std::string& activity() const noexcept { return activity_; }
    [[nodiscard]] std::size_t queued() const noexcept { return queue_.size(); }
    [[nodiscard]] const std::string& error() const noexcept { return error_; }
    // Increases with every new error, so the host can show each one once.
    [[nodiscard]] std::uint64_t error_serial() const noexcept { return error_serial_; }
    // Increases with every completed export; exported() is its destination.
    [[nodiscard]] std::uint64_t export_serial() const noexcept { return export_serial_; }
    [[nodiscard]] const std::filesystem::path& exported() const noexcept { return exported_; }
    [[nodiscard]] const Digests& digests() const noexcept { return digests_; }
    [[nodiscard]] const std::vector<Detection>& identity() const noexcept { return identity_; }

    // What finished since the last call, for the case timeline: {action, detail}, in English.
    std::vector<std::pair<std::string, std::string>> take_events() { return std::exchange(events_, {}); }

private:
    struct Artifacts {
        ScanResult scan;
        std::vector<HexAnnotation> annotations;
    };
    struct Triage {
        std::vector<EntropyPoint> entropy;
        StringResult strings;
    };
    struct Decode {
        ui::DisassembleRequest request;
        DisassemblyResult result;
    };
    struct SamplesReport {
        std::string channel;
        ui::SteganalysisReport report;
    };
    struct Executable {
        std::shared_ptr<const ExecutableInfo> info;
        std::string note; // Why there is no metadata, for a tolerant (full analysis) run.
        std::vector<Finding> indicators;
    };
    struct Identity {
        std::vector<Detection> formats;
    };
    struct Hash {
        Digests digests;
    };
    struct Exported {
        std::filesystem::path path;
        std::string sha256;
    };
    struct Partitions {
        std::optional<PartitionTable> table;
    };
    struct Volume {
        FatVolume volume;
    };
    struct Archive {
        ZipInfo zip;
    };
    struct Pdf {
        PdfInfo info;
        Range range;
    };
    struct Rules {
        RuleScanResult result;
        std::string name;
    };
    using Result = std::variant<HexSearchResult, Artifacts, Triage, Executable, Decode, DiffResult,
        SamplesReport, FragmentSearch, Identity, Hash, Exported, Partitions, Volume, Archive, Pdf, Rules, ui::JpegReport>;
    using Work = std::function<Result(const ByteSource&, std::stop_token)>;
    enum class Kind { primary, comparison };
    struct Job {
        std::string label;
        Kind kind{};
        Work work;
    };

    void enqueue(std::string label, Work work, Kind kind = Kind::primary);
    void start_next();
    void queue_analysis(ui::AnalysisKind kind, Range range, bool tolerant = false);
    void drop_jobs(Kind kind) noexcept;

    Evidence source_;
    Evidence comparison_;
    std::uint64_t evidence_revision_{};
    std::uint64_t source_revision_{};
    std::vector<Detection> identity_;
    Digests digests_;
    std::optional<Partitions> partitions_;
    std::optional<FatVolume> volume_;
    std::optional<ZipInfo> archive_;
    std::optional<Pdf> pdf_;
    std::optional<Rules> rules_;
    std::optional<ui::JpegReport> jpeg_;
    std::vector<std::pair<std::string, std::string>> events_;
    std::optional<HexSearchResult> search_;
    std::optional<Artifacts> artifacts_;
    std::optional<Triage> triage_;
    Executable executable_;
    std::optional<Decode> decode_;
    std::optional<DiffResult> diff_;
    std::optional<SamplesReport> samples_;
    std::optional<FragmentSearch> fragments_;
    std::string error_;
    std::uint64_t error_serial_{};
    std::filesystem::path exported_;
    std::uint64_t export_serial_{};
    std::deque<Job> queue_;
    std::string activity_;
    Kind running_kind_{};
    std::future<Result> result_;
    std::optional<std::jthread> worker_;
};

} // namespace cybinarylab::app
