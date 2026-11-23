#include "chat_history.hpp"

#include <cymcp/core.hpp>

#include <algorithm>

namespace cybinarylab::app {
namespace {

void check_stop(std::stop_token stop) {
    if (stop.stop_requested()) throw Error(ErrorCode::cancelled, "Chat history lookup cancelled");
}

cymcp::Json evidence_key(const Evidence& evidence, std::stop_token stop) {
    if (!evidence.bytes) return nullptr;
    const auto path = std::filesystem::canonical(evidence.path);
    return {cymcp::path_utf8(path), sha256(*evidence.bytes, evidence.bytes->extent(), stop)};
}

} // namespace

std::filesystem::path chat_history_directory(const std::filesystem::path& root,
    const Evidence& primary, const Evidence& comparison, std::stop_token stop) {
    if (root.empty() || !primary.bytes) return {};
    check_stop(stop);
    const cymcp::Json key = {"cybinarylab-evidence-chat-v1", evidence_key(primary, stop), evidence_key(comparison, stop)};
    return root / cymcp::sha256(key.dump());
}

ChatHistory read_chat_history(std::filesystem::path directory, std::stop_token stop) {
    ChatHistory result{std::move(directory), {}};
    if (result.directory.empty()) return result;
    check_stop(stop);
    const auto status = std::filesystem::symlink_status(result.directory);
    if (!std::filesystem::exists(status)) return result;
    if (!std::filesystem::is_directory(status)) throw cymcp::Error("UnsafePath", "Chat history path must be a directory");
    constexpr auto options = std::filesystem::directory_options::skip_permission_denied;
    for (const auto& provider : std::filesystem::directory_iterator(result.directory, options)) {
        check_stop(stop);
        if (!std::filesystem::is_directory(provider.symlink_status())) continue;
        const auto name = cymcp::path_utf8(provider.path().filename());
        // One unreadable provider folder must not hide the others or disable saving.
        try {
            for (const auto& checkpoint : std::filesystem::directory_iterator(provider.path(), options)) {
                check_stop(stop);
                if (checkpoint.path().extension() != ".json" || !std::filesystem::is_regular_file(checkpoint.symlink_status())) continue;
                const auto id = cymcp::path_utf8(checkpoint.path().stem());
                if (id.empty() || id.size() > 128 || id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")
                        != std::string::npos) continue;
                result.entries.push_back({name, id, checkpoint.last_write_time()});
            }
        } catch (const std::filesystem::filesystem_error&) {
            continue;
        }
    }
    std::ranges::sort(result.entries, std::greater{}, &SavedChat::modified);
    return result;
}

} // namespace cybinarylab::app
