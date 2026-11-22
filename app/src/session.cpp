#include "session.hpp"

#include <algorithm>
#include <chrono>
#include <limits>
#include <type_traits>
#include <utility>

namespace cybinarylab::app {

void Session::open(const std::filesystem::path& path, bool comparison) {
    if (!std::filesystem::is_regular_file(path)) throw Error(ErrorCode::io, "Select a regular file");
    Evidence next{std::filesystem::absolute(path), std::make_shared<FileSource>(path)};
    cancel();
    ++evidence_revision_;
    error_.clear();
    diff_.reset();
    if (comparison) {
        comparison_ = std::move(next);
        return;
    }
    source_ = std::move(next);
    search_.reset();
    artifacts_.reset();
    triage_.reset();
    executable_.reset();
    decode_.reset();
    samples_.reset();
    fragments_.reset();
}

void Session::clear_comparison() {
    if (!comparison_.bytes) return;
    cancel();
    ++evidence_revision_;
    comparison_ = {};
    diff_.reset();
}

void Session::launch(Work work) {
    if (!source_.bytes || worker_) return;
    std::promise<Result> completion;
    auto future = completion.get_future();
    worker_.emplace([source = source_.bytes, work = std::move(work), completion = std::move(completion)]
        (std::stop_token stop) mutable {
        try {
            completion.set_value(work(*source, stop));
        } catch (...) {
            completion.set_exception(std::current_exception());
        }
    });
    result_ = std::move(future);
    error_.clear();
}

void Session::submit(ui::Request request) {
    if (auto* search = std::get_if<ui::HexSearchRequest>(&request)) {
        launch([search = std::move(*search)](const ByteSource& bytes, std::stop_token stop) {
            return find_hex(bytes, search.range, search.pattern, {}, stop);
        });
        return;
    }
    if (auto* decode = std::get_if<ui::DisassembleRequest>(&request)) {
        if (executable_) {
            launch([executable = executable_, request = *decode](const ByteSource& bytes, std::stop_token stop) {
                return Decode{request, disassemble_section(bytes, *executable, request.image_index,
                    request.section_index, request.options, stop)};
            });
        }
        return;
    }
    const auto* analyze = std::get_if<ui::AnalyzeRequest>(&request);
    if (!analyze) return;
    const auto range = analyze->range;
    switch (analyze->kind) {
    case ui::AnalysisKind::signatures:
        launch([range](const ByteSource& bytes, std::stop_token stop) {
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
        launch([range](const ByteSource& bytes, std::stop_token stop) {
            const auto step = std::max<Offset>(4096, range.length / 4096 + 1);
            const auto bounded_step = static_cast<std::size_t>(std::min<Offset>(step, std::numeric_limits<std::size_t>::max()));
            return Triage{entropy(bytes, range, {.step_bytes = bounded_step}, stop), find_ascii_strings(bytes, range, {}, stop)};
        });
        break;
    case ui::AnalysisKind::executable:
        launch([range](const ByteSource& bytes, std::stop_token stop) -> Executable {
            return std::make_shared<ExecutableInfo>(inspect_executable(bytes, range, {}, stop));
        });
        break;
    case ui::AnalysisKind::compare:
        if (comparison_.bytes) {
            launch([range, peer = comparison_.bytes](const ByteSource& bytes, std::stop_token stop) {
                auto right = peer->extent();
                if (range != bytes.extent()) {
                    right.offset = std::min(range.offset, peer->size());
                    right.length = std::min(range.length, peer->size() - right.offset);
                }
                return diff_bytes(bytes, range, *peer, right, {}, stop);
            });
        }
        break;
    }
}

void Session::submit(SampleRequest request) {
    launch([request](const ByteSource& bytes, std::stop_token stop) {
        const auto samples = decode_samples(bytes, request.range, {}, stop);
        const auto bits = bit_statistics(samples, request.channel, request.bit, stop);
        auto result = SamplesReport{samples.channels.at(request.channel), {{}, request.bit, bits, {}}};
        if (samples.domain == SampleDomain::image && request.bit == 0) {
            result.report.rs = rs_statistics(samples, request.channel, stop);
        }
        return result;
    });
}

void Session::submit(RecoveryRequest request) {
    launch([request](const ByteSource& bytes, std::stop_token stop) {
        const auto headers = find_fragment_headers(bytes, request.area, request.block_size, 1, stop);
        if (headers.hits.empty()) throw Error(ErrorCode::invalid_format, "No supported file signature in the first block");
        return recover_fragmented_blocks(bytes, request.area, headers.hits.front(), request.block_size, {}, stop);
    });
}

void Session::cancel() noexcept {
    if (worker_) worker_->request_stop();
}

void Session::poll() {
    if (!worker_ || result_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    const bool cancelled = worker_->get_stop_token().stop_requested();
    worker_.reset();
    try {
        auto result = result_.get();
        if (cancelled) return;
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
        }, std::move(result));
    } catch (const std::exception& error) {
        if (!cancelled) error_ = error.what();
    }
}

ui::WorkspaceData Session::view() const {
    ui::WorkspaceData out{};
    out.source = source_.bytes.get();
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
    out.executable = executable_.get();
    out.comparison_available = comparison_.bytes != nullptr;
    out.busy = worker_.has_value();
    out.error = error_;
    return out;
}

} // namespace cybinarylab::app
