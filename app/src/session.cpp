#include "session.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <limits>
#include <type_traits>
#include <utility>

namespace cybinarylab::app {

void Session::open(const std::filesystem::path& path, bool comparison) {
    if (!std::filesystem::is_regular_file(path)) throw Error(ErrorCode::io, "Select a regular file");
    Evidence next{std::filesystem::absolute(path), std::make_shared<FileSource>(path)};
    ++evidence_revision_;
    error_.clear();
    diff_.reset();
    if (comparison) {
        // Only work that reads the comparison is stale: analyses of the evidence keep running.
        drop_jobs(Kind::comparison);
        comparison_ = std::move(next);
        return;
    }
    drop_jobs(Kind::primary);
    drop_jobs(Kind::comparison);
    ++source_revision_;
    source_ = std::move(next);
    identity_.clear();
    sha256_.clear();
    search_.reset();
    artifacts_.reset();
    triage_.reset();
    executable_ = {};
    decode_.reset();
    samples_.reset();
    fragments_.reset();
    enqueue("Identifying the format", [](const ByteSource& bytes, std::stop_token stop) -> Result {
        return Identity{SignatureScanner{}.identify(bytes, bytes.extent(), {}, stop)};
    });
    if (source_.bytes->size() <= automatic_hash_limit) queue_analysis(ui::AnalysisKind::hash, source_.bytes->extent());
}

void Session::clear_comparison() {
    if (!comparison_.bytes) return;
    drop_jobs(Kind::comparison);
    ++evidence_revision_;
    comparison_ = {};
    diff_.reset();
}

void Session::report_error(std::string error) {
    error_ = std::move(error);
    ++error_serial_;
}

void Session::drop_jobs(Kind kind) noexcept {
    std::erase_if(queue_, [kind](const Job& job) { return job.kind == kind; });
    if (worker_ && running_kind_ == kind) worker_->request_stop();
}

void Session::enqueue(std::string label, Work work, Kind kind) {
    if (!source_.bytes) return;
    queue_.push_back({std::move(label), kind, std::move(work)});
    start_next();
}

void Session::start_next() {
    if (worker_ || queue_.empty() || !source_.bytes) return;
    auto job = std::move(queue_.front());
    queue_.pop_front();
    std::promise<Result> completion;
    auto future = completion.get_future();
    worker_.emplace([source = source_.bytes, work = std::move(job.work), completion = std::move(completion)]
        (std::stop_token stop) mutable {
        try {
            completion.set_value(work(*source, stop));
        } catch (...) {
            completion.set_exception(std::current_exception());
        }
    });
    result_ = std::move(future);
    activity_ = std::move(job.label);
    running_kind_ = job.kind;
}

void Session::queue_analysis(ui::AnalysisKind kind, Range range, bool tolerant) {
    switch (kind) {
    case ui::AnalysisKind::hash:
        enqueue("Computing SHA-256", [range](const ByteSource& bytes, std::stop_token stop) -> Result {
            return Hash{sha256(bytes, range, stop)};
        });
        break;
    case ui::AnalysisKind::signatures:
        enqueue("Scanning for embedded files", [range](const ByteSource& bytes, std::stop_token stop) -> Result {
            Artifacts result{SignatureScanner{}.scan(bytes, range, {.include_unverified = true}, stop), {}};
            for (const auto& hit : result.scan.hits) {
                if (stop.stop_requested() || result.annotations.size() == 64) break;
                if (hit.verification == Verification::structure) {
                    result.annotations.push_back(annotate_detection(bytes, hit, {}, stop));
                }
            }
            return result;
        });
        break;
    case ui::AnalysisKind::triage:
        enqueue("Extracting strings and entropy", [range](const ByteSource& bytes, std::stop_token stop) -> Result {
            const auto step = std::max<Offset>(4096, range.length / 4096 + 1);
            const auto bounded_step = static_cast<std::size_t>(std::min<Offset>(step, std::numeric_limits<std::size_t>::max()));
            return Triage{entropy(bytes, range, {.step_bytes = bounded_step}, stop), find_ascii_strings(bytes, range, {}, stop)};
        });
        break;
    case ui::AnalysisKind::executable:
        if (!lief_available()) break;
        enqueue("Inspecting the executable", [range, tolerant](const ByteSource& bytes, std::stop_token stop) -> Result {
            try {
                return Executable{std::make_shared<ExecutableInfo>(inspect_executable(bytes, range, {}, stop)), {}};
            } catch (const Error& error) {
                if (!tolerant || error.code() == ErrorCode::cancelled) throw;
                if (error.code() == ErrorCode::invalid_format || error.code() == ErrorCode::unsupported) {
                    return Executable{nullptr, "Not a PE, ELF or Mach-O executable."};
                }
                return Executable{nullptr, error.what()};
            }
        });
        break;
    case ui::AnalysisKind::compare:
        if (comparison_.bytes) {
            enqueue("Comparing files", [range, peer = comparison_.bytes](const ByteSource& bytes, std::stop_token stop) -> Result {
                auto right = peer->extent();
                if (range != bytes.extent()) {
                    right.offset = std::min(range.offset, peer->size());
                    right.length = std::min(range.length, peer->size() - right.offset);
                }
                return diff_bytes(bytes, range, *peer, right, {}, stop);
            }, Kind::comparison);
        }
        break;
    case ui::AnalysisKind::full:
        if (sha256_.empty() && std::ranges::none_of(queue_, [](const Job& job) { return job.label == "Computing SHA-256"; })
            && activity_ != "Computing SHA-256") {
            queue_analysis(ui::AnalysisKind::hash, source_.bytes->extent());
        }
        queue_analysis(ui::AnalysisKind::signatures, range);
        queue_analysis(ui::AnalysisKind::triage, range);
        queue_analysis(ui::AnalysisKind::executable, range, true);
        if (comparison_.bytes) queue_analysis(ui::AnalysisKind::compare, range);
        break;
    }
}

void Session::submit(ui::Request request) {
    if (!source_.bytes) return;
    if (auto* search = std::get_if<ui::HexSearchRequest>(&request)) {
        enqueue("Searching", [search = std::move(*search)](const ByteSource& bytes, std::stop_token stop) -> Result {
            return find_hex(bytes, search.range, search.pattern, {}, stop);
        });
    } else if (auto* decode = std::get_if<ui::DisassembleRequest>(&request)) {
        if (executable_.info) {
            enqueue("Disassembling", [executable = executable_.info, request = *decode]
                (const ByteSource& bytes, std::stop_token stop) -> Result {
                return Decode{request, disassemble_section(bytes, *executable, request.image_index,
                    request.section_index, request.options, stop)};
            });
        }
    } else if (auto* analyze = std::get_if<ui::AnalyzeRequest>(&request)) {
        queue_analysis(analyze->kind, analyze->range);
    } else if (auto* bits = std::get_if<ui::BitPlaneRequest>(&request)) {
        enqueue("Analyzing the bit plane", [request = *bits](const ByteSource& bytes, std::stop_token stop) -> Result {
            const auto samples = decode_samples(bytes, request.range, {}, stop);
            if (request.channel >= samples.channels.size()) {
                throw Error(ErrorCode::invalid_argument, "Channel " + std::to_string(request.channel)
                    + " does not exist: the samples have " + std::to_string(samples.channels.size()) + " channel(s).");
            }
            if (request.bit >= samples.bits_per_sample) {
                throw Error(ErrorCode::invalid_argument, "Bit " + std::to_string(request.bit)
                    + " does not exist: the samples have " + std::to_string(samples.bits_per_sample) + " bits.");
            }
            const auto statistics = bit_statistics(samples, request.channel, request.bit, stop);
            auto result = SamplesReport{samples.channels[request.channel], {{}, request.bit, statistics, {}}};
            if (samples.domain == SampleDomain::image && request.bit == 0) {
                result.report.rs = rs_statistics(samples, request.channel, stop);
            }
            return result;
        });
    } else if (auto* carve = std::get_if<ui::CarveRequest>(&request)) {
        enqueue("Recovering fragments", [request = *carve](const ByteSource& bytes, std::stop_token stop) -> Result {
            const auto headers = find_fragment_headers(bytes, request.area, request.block_size, 1, stop);
            if (headers.hits.empty()) {
                throw Error(ErrorCode::invalid_format, "The first block of the area holds no PNG, ZIP, BMP or WAV header.");
            }
            return recover_fragmented_blocks(bytes, request.area, headers.hits.front(), request.block_size, {}, stop);
        });
    }
}

void Session::export_to(ui::ExportRequest request, std::filesystem::path destination) {
    enqueue("Exporting", [request = std::move(request), destination = std::move(destination)]
        (const ByteSource& bytes, std::stop_token stop) -> Result {
        auto staged = destination;
        staged += ".part";
        try {
            {
                std::ofstream out(staged, std::ios::binary | std::ios::trunc);
                if (!out) throw Error(ErrorCode::io, "Cannot write the exported file");
                for (const auto& extent : request.extents) copy_bytes(bytes, extent, out, stop);
                out.flush();
                if (!out) throw Error(ErrorCode::io, "Cannot write the exported file");
            }
            std::filesystem::rename(staged, destination);
        } catch (...) {
            std::error_code ignored;
            std::filesystem::remove(staged, ignored);
            throw;
        }
        return Exported{destination};
    });
}

void Session::cancel() noexcept {
    queue_.clear();
    if (worker_) worker_->request_stop();
}

void Session::poll() {
    if (!worker_ || result_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    const bool cancelled = worker_->get_stop_token().stop_requested();
    worker_.reset();
    activity_.clear();
    try {
        auto result = result_.get();
        if (!cancelled) {
            std::visit([&](auto&& value) {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, HexSearchResult>) search_ = std::move(value);
                else if constexpr (std::is_same_v<T, Artifacts>) artifacts_ = std::move(value);
                else if constexpr (std::is_same_v<T, Triage>) triage_ = std::move(value);
                else if constexpr (std::is_same_v<T, Executable>) {
                    executable_ = std::move(value);
                    decode_.reset();
                } else if constexpr (std::is_same_v<T, Decode>) decode_ = std::move(value);
                else if constexpr (std::is_same_v<T, DiffResult>) diff_ = std::move(value);
                else if constexpr (std::is_same_v<T, SamplesReport>) {
                    samples_ = std::move(value);
                    samples_->report.channel = samples_->channel;
                } else if constexpr (std::is_same_v<T, FragmentSearch>) fragments_ = std::move(value);
                else if constexpr (std::is_same_v<T, Identity>) identity_ = std::move(value.formats);
                else if constexpr (std::is_same_v<T, Hash>) sha256_ = std::move(value.sha256);
                else if constexpr (std::is_same_v<T, Exported>) {
                    exported_ = std::move(value.path);
                    ++export_serial_;
                }
            }, std::move(result));
        }
    } catch (const std::exception& error) {
        if (!cancelled) report_error(error.what());
    }
    start_next();
}

ui::WorkspaceData Session::view() const {
    ui::WorkspaceData out{};
    out.source = source_.bytes.get();
    out.identity = identity_;
    out.sha256 = sha256_;
    if (search_) out.search = &*search_;
    if (artifacts_) {
        out.signatures = &artifacts_->scan;
        out.annotations = artifacts_->annotations;
    }
    if (triage_) {
        out.entropy = &triage_->entropy;
        out.strings = &triage_->strings;
    }
    if (decode_) {
        const auto& request = decode_->request;
        out.disassembly = {request.image_index, request.section_index, request.options.arm_mode, &decode_->result};
    }
    if (diff_) out.diff = &*diff_;
    if (samples_) out.steganalysis = &samples_->report;
    if (fragments_) out.fragments = &*fragments_;
    out.executable = executable_.info.get();
    out.executable_note = executable_.note;
    out.comparison = comparison_.bytes.get();
    out.comparison_available = comparison_.bytes != nullptr;
    out.busy = worker_.has_value();
    out.activity = activity_;
    out.queued = queue_.size();
    return out;
}

} // namespace cybinarylab::app
