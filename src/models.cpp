#include <cybinarylab/models.hpp>

#include "detail.hpp"

#include <fstream>
#include <random>

namespace cybinarylab {
namespace {

using namespace detail;
namespace fs = std::filesystem;

void validate_asset(const ModelAsset& model, Offset max_model_bytes) {
    require(model.sha256.size() == 64 && std::ranges::all_of(model.sha256, [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    }), ErrorCode::invalid_argument, "Model requires a lowercase SHA-256 digest");
    require(model.size > 0 && model.size <= max_model_bytes, ErrorCode::limit_exceeded,
        "Model size is outside the configured limit");
}

void verify_file(const fs::path& path, const ModelAsset& model, std::stop_token stop) {
    const FileSource source(path);
    require(source.size() == model.size && sha256(source, source.extent(), stop) == model.sha256,
        ErrorCode::integrity, "Model size or SHA-256 mismatch");
}

class StagingDirectory {
public:
    explicit StagingDirectory(const fs::path& parent) {
        std::random_device random;
        for (int attempt = 0; attempt < 16; ++attempt) {
            auto candidate = parent / (".download-" + std::to_string(random()) + "-" + std::to_string(random()));
            std::error_code error;
            if (fs::create_directory(candidate, error)) {
                path_ = std::move(candidate);
                return;
            }
            require(!error || error == std::errc::file_exists, ErrorCode::io, "Cannot stage model");
        }
        throw Error(ErrorCode::io, "Cannot allocate a unique model staging path");
    }

    ~StagingDirectory() {
        std::error_code ignored;
        fs::remove(file(), ignored);
        fs::remove(path_, ignored);
    }

    StagingDirectory(const StagingDirectory&) = delete;
    StagingDirectory& operator=(const StagingDirectory&) = delete;

    [[nodiscard]] fs::path file() const { return path_ / "asset.part"; }

private:
    fs::path path_;
};

} // namespace

ModelStore::ModelStore(fs::path directory, Offset max_model_bytes)
    : directory_(std::move(directory)), max_model_bytes_(max_model_bytes) {
    require(!directory_.empty() && max_model_bytes_ > 0, ErrorCode::invalid_argument, "Invalid model store");
}

std::optional<fs::path> ModelStore::find(const ModelAsset& model, std::stop_token stop) const {
    check_stop(stop);
    validate_asset(model, max_model_bytes_);
    const auto path = directory_ / (model.sha256 + ".model");
    std::error_code error;
    const auto info = fs::symlink_status(path, error);
    if (info.type() == fs::file_type::not_found || error == std::errc::no_such_file_or_directory) {
        return std::nullopt;
    }
    require(!error && fs::is_regular_file(info), ErrorCode::io, "Cached model must be a regular file");
    verify_file(path, model, stop);
    return path;
}

fs::path ModelStore::install(const ModelAsset& model, const Download& download, std::stop_token stop) const {
    if (auto installed = find(model, stop)) return *installed;
    require(static_cast<bool>(download) && model.url.starts_with("https://") && model.url.size() > 8,
        ErrorCode::invalid_argument, "Model installation requires an HTTPS URL and a downloader");
    std::error_code error;
    fs::create_directories(directory_, error);
    require(!error, ErrorCode::io, "Cannot create model cache");
    const StagingDirectory staging(directory_);
    const auto temporary = staging.file();

    {
        auto input = download(model.url, stop);
        require(input && *input, ErrorCode::io, "Cannot open model download");
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        require(static_cast<bool>(output), ErrorCode::io, "Cannot open staged model");
        std::array<char, block_size> block{};
        for (auto remaining = model.size; remaining != 0;) {
            check_stop(stop);
            const auto size = static_cast<std::streamsize>(std::min<Offset>(remaining, block.size()));
            input->read(block.data(), size);
            require(!input->bad(), ErrorCode::io, "Model download failed");
            require(input->gcount() == size, ErrorCode::integrity, "Model download ended before expected size");
            output.write(block.data(), size);
            require(static_cast<bool>(output), ErrorCode::io, "Cannot write staged model");
            remaining -= static_cast<Offset>(size);
        }
        const auto extra = input->peek();
        require(!input->bad(), ErrorCode::io, "Model download failed");
        require(extra == std::istream::traits_type::eof(), ErrorCode::integrity,
            "Model download exceeded expected size");
        output.close();
        require(static_cast<bool>(output), ErrorCode::io, "Cannot close staged model");
    }

    verify_file(temporary, model, stop);
    check_stop(stop);
    const auto destination = directory_ / (model.sha256 + ".model");
    fs::rename(temporary, destination, error);
    if (error) {
        if (auto installed = find(model, stop)) return *installed;
        throw Error(ErrorCode::io, "Cannot publish verified model");
    }
    return destination;
}

void AnalysisPipeline::add(std::shared_ptr<const Analyzer> analyzer) {
    require(analyzer && !analyzer->id().empty() && !std::ranges::any_of(analyzers_, [&](const auto& existing) {
        return existing->id() == analyzer->id();
    }), ErrorCode::invalid_argument, "Analyzer requires a unique non-empty ID");
    analyzers_.push_back(std::move(analyzer));
}

std::vector<AnalyzerReport> AnalysisPipeline::run(const AnalysisContext& context) const {
    check_range(context.source, context.available);
    check_stop(context.stop);
    std::vector<AnalyzerReport> reports;
    reports.reserve(analyzers_.size());
    for (const auto& analyzer : analyzers_) {
        check_stop(context.stop);
        auto result = analyzer->analyze(context);
        for (const auto& finding : result.findings) {
            require(!finding.bytes || context.available.contains(*finding.bytes), ErrorCode::invalid_argument,
                "Analyzer returned an out-of-range finding");
        }
        reports.push_back({std::string(analyzer->id()), std::move(result)});
    }
    return reports;
}

} // namespace cybinarylab
