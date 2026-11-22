#pragma once

#include "session.hpp"

namespace cybinarylab::app {

struct SavedChat {
    std::string provider;
    std::string id;
    std::filesystem::file_time_type modified;
};

struct ChatHistory {
    std::filesystem::path directory;
    std::vector<SavedChat> entries;
};

// An evidence set is ordered: e1 is primary, e2 is the optional comparison.
[[nodiscard]] std::filesystem::path chat_history_directory(const std::filesystem::path& root,
    const Evidence& primary, const Evidence& comparison, std::stop_token stop = {});
[[nodiscard]] ChatHistory read_chat_history(std::filesystem::path directory, std::stop_token stop = {});

} // namespace cybinarylab::app
