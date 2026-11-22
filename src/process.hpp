#pragma once

#include <cybinarylab/source.hpp>

#include <chrono>

namespace cybinarylab::detail {

int run_process(const std::filesystem::path& executable, std::span<const std::filesystem::path> arguments,
    const std::filesystem::path& output, const std::filesystem::path& errors,
    std::chrono::milliseconds timeout, Offset max_output_bytes, std::stop_token stop);

} // namespace cybinarylab::detail
