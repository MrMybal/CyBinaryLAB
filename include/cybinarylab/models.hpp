#pragma once

#include <cybinarylab/source.hpp>

#include <functional>
#include <istream>
#include <optional>
#include <string_view>

namespace cybinarylab {

struct ModelAsset {
    std::string url;
    std::string sha256; // Lowercase hexadecimal, from the host's trusted model catalog.
    Offset size{};
};

using Download = std::function<std::unique_ptr<std::istream>(std::string_view, std::stop_token)>;

class CYBINARYLAB_EXPORT ModelStore {
public:
    explicit ModelStore(std::filesystem::path directory, Offset max_model_bytes = 16ull << 30);

    [[nodiscard]] std::optional<std::filesystem::path> find(
        const ModelAsset& model, std::stop_token stop = {}) const;
    [[nodiscard]] std::filesystem::path install(
        const ModelAsset& model, const Download& download, std::stop_token stop = {}) const;

private:
    std::filesystem::path directory_;
    Offset max_model_bytes_;
};

enum class FindingKind { observation, statistical_signal, validated_artifact };
enum class AnalysisStatus { completed, not_applicable, model_required, unsupported };

struct Finding {
    FindingKind kind{};
    std::string code;
    std::string detail;
    std::optional<Range> bytes;
    std::optional<double> score;
};

struct AnalysisContext {
    const ByteSource& source;
    Range available;
    const ModelStore* models{};
    std::stop_token stop;
};

struct AnalysisResult {
    AnalysisStatus status{AnalysisStatus::completed};
    std::vector<Finding> findings;
    std::vector<ModelAsset> required_models;
};

// Implemented by the host or an independently distributed analyzer.
class CYBINARYLAB_EXPORT Analyzer {
public:
    virtual ~Analyzer() = default;
    [[nodiscard]] virtual std::string_view id() const noexcept = 0;
    [[nodiscard]] virtual AnalysisResult analyze(const AnalysisContext& context) const = 0;
};

struct AnalyzerReport {
    std::string analyzer;
    AnalysisResult result;
};

class CYBINARYLAB_EXPORT AnalysisPipeline {
public:
    void add(std::shared_ptr<const Analyzer> analyzer);
    [[nodiscard]] std::vector<AnalyzerReport> run(const AnalysisContext& context) const;

private:
    std::vector<std::shared_ptr<const Analyzer>> analyzers_;
};

} // namespace cybinarylab
