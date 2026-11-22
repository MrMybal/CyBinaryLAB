#pragma once

#include "chat_history.hpp"
#include "evidence_mcp.hpp"

#include <cymcp/chat_ui.hpp>

namespace cybinarylab::app {

void register_chat_translations();

[[nodiscard]] cymcp::ChatConnection evidence_chat_connection(const Session&, std::string provider,
    std::string endpoint, std::string model, std::string api_key,
    const std::filesystem::path& history_directory = {}, std::string saved_id = {});

class EvidenceChat {
public:
    ~EvidenceChat();
    void set_history_root(std::filesystem::path root) { history_root_ = std::move(root); }
    void poll(const Session&);
    void draw(const Session&);

private:
    struct ConversationUi {
        cymcp::ChatController controller;
        cymcp::ChatPanel panel{controller};
        std::uint64_t observed_revision{};
        std::string storage_id;
    };

    void load_history(const Session&);
    void select_provider(int);
    void draw_history_picker();

    std::filesystem::path history_root_;
    std::optional<ChatHistory> history_;
    std::future<ChatHistory> history_job_;
    std::stop_source history_stop_;
    std::uint64_t history_revision_{};
    std::uint64_t history_job_revision_{};
    std::string selected_history_id_;
    std::string history_error_;
    bool history_refresh_{};
    std::optional<ConversationUi> chat_;
    std::uint64_t evidence_revision_{};
    bool retiring_{};
    bool collapse_settings_{};
    bool expand_settings_{};
    int provider_{};
    std::array<char, 512> endpoint_{"http://127.0.0.1:11434"};
    std::array<char, 192> model_{};
    std::array<char, 512> api_key_{};
    std::string error_;
};

} // namespace cybinarylab::app
