#pragma once

#include <cybinarylab/ui/workspace.hpp>

#include <functional>
#include <future>
#include <thread>
#include <utility>

namespace cybinarylab::app {

struct Evidence {
    std::filesystem::path path;
    std::shared_ptr<const FileSource> bytes;
};

struct SampleRequest {
    Range range;
    std::uint32_t channel{};
    std::uint8_t bit{};
};

struct RecoveryRequest {
    Range area;
    Offset block_size{};
};

class Session {
public:
    void open(const std::filesystem::path& path, bool comparison = false);
    void clear_comparison();
    void submit(ui::Request request);
    void submit(SampleRequest request);
    void submit(RecoveryRequest request);
    void cancel() noexcept;
    void poll();
    void report_error(std::string error) { error_ = std::move(error); }

    [[nodiscard]] ui::WorkspaceData view() const;
    [[nodiscard]] const Evidence& source() const noexcept { return source_; }
    [[nodiscard]] const Evidence& comparison() const noexcept { return comparison_; }
    [[nodiscard]] std::uint64_t evidence_revision() const noexcept { return evidence_revision_; }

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
    using Executable = std::shared_ptr<const ExecutableInfo>;
    using Result = std::variant<HexSearchResult, Artifacts, Triage, Executable, Decode, DiffResult,
        SamplesReport, FragmentSearch>;
    using Work = std::function<Result(const ByteSource&, std::stop_token)>;

    void launch(Work work);

    Evidence source_;
    Evidence comparison_;
    std::uint64_t evidence_revision_{};
    std::optional<HexSearchResult> search_;
    std::optional<Artifacts> artifacts_;
    std::optional<Triage> triage_;
    Executable executable_;
    std::optional<Decode> decode_;
    std::optional<DiffResult> diff_;
    std::optional<SamplesReport> samples_;
    std::optional<FragmentSearch> fragments_;
    std::string error_;
    std::future<Result> result_;
    std::optional<std::jthread> worker_;
};

} // namespace cybinarylab::app
