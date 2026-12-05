#include "evidence_chat.hpp"

#include <cyui/Core.h>

#include <algorithm>
#include <chrono>
#include <iostream>

namespace {

void wait_for_chat(cymcp::ChatController& chat) {
    const auto deadline = cymcp::Clock::now() + std::chrono::seconds(12);
    while (chat.state().busy && cymcp::Clock::now() < deadline) {
        chat.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    if (chat.state().busy) throw std::runtime_error("Chat did not finish");
    if (!chat.state().error_code.empty()) {
        throw std::runtime_error(chat.state().error_code + " " + chat.state().error_message);
    }
}

void render_chat(cymcp::ChatController& chat) {
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1000, 800};
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    cyui::apply();
    cyui::loadFonts();
    int vertices{};
    {
        cymcp::ChatPanel panel(chat);
        for (int frame = 0; frame < 2; ++frame) {
            ImGui::NewFrame();
            ImGui::SetNextWindowSize({900, 700});
            ImGui::Begin("Chat test");
            panel.draw();
            ImGui::End();
            ImGui::Render();
            vertices = ImGui::GetDrawData()->TotalVtxCount;
        }
    }
    ImGui::DestroyContext();
    if (!vertices) throw std::runtime_error("Connected chat panel produced no draw data");
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 5 || argc > 6) throw std::runtime_error("Expected loopback URL, evidence, history root and test mode");
        const std::string_view mode(argv[4]);
        cybinarylab::app::Session session;
        session.open(std::filesystem::path(argv[2]));
        if (argc == 6) session.open(std::filesystem::path(argv[5]), true);
        const auto directory = cybinarylab::app::chat_history_directory(argv[3], session.source(), session.comparison());
        const auto history = cybinarylab::app::read_chat_history(directory);
        if (mode == "separate") {
            if (!history.entries.empty()) throw std::runtime_error("A different evidence scope inherited a conversation");
            return 0;
        }
        const bool resume = mode == "resume";
        if (history.entries.size() != (mode == "first" ? 0u : 1u)) {
            throw std::runtime_error("Unexpected number of saved conversations before opening the chat");
        }
        auto connection = cybinarylab::app::evidence_chat_connection(session, "ollama", argv[1],
            resume ? "different-selected-model" : "fixture-model", "fixture-auth-only", directory,
            resume ? history.entries.front().id : std::string{});
        bool denied = false;
        try {
            (void)connection.provider.tools->invoke("cy_tools_call", {{"name", "evidence.read_bytes"},
                {"arguments", {{"evidence", "e2"}, {"offset", 0}, {"length", 2}}}});
        } catch (const cymcp::Error& error) {
            if (error.code != "EvidenceNotFound") throw;
            denied = true;
        }
        if (!denied) throw std::runtime_error("An unopened evidence ID was available to the chat");
        if (std::ranges::any_of(connection.provider.tools->describe(), [](const auto& entry) {
                return entry.at("name") == "cy_tools_execute";
            })) {
            const auto result = connection.provider.tools->invoke("cy_tools_execute", {{"code",
                "const files=await tools.call('evidence.list',{});"
                "return (await tools.call('evidence.read_bytes',{evidence:files.evidence[0].id,offset:0,length:2})).hex;"}});
            if (result.at("result") != "4d5a" || result.at("calls") != 2)
                throw std::runtime_error("The chat gateway failed to chain native evidence APIs");
        }

        cymcp::ChatController controller;
        controller.open(std::move(connection));
        wait_for_chat(controller);
        if (!controller.state().connected) throw std::runtime_error("The fixture provider did not connect");
        if (resume) {
            const auto& prior = controller.state().messages;
            if (prior.empty() || prior.front().markdown != "What are the first two bytes of evidence e1?"
                || prior.back().markdown != "e1 at offset 0 starts with 4d5a.") {
                throw std::runtime_error("Reopening the evidence did not restore its previous dialogue");
            }
        } else if (!controller.state().messages.empty()) {
            throw std::runtime_error("A new conversation reused old messages");
        }
        controller.send(resume ? "Continue the analysis." : "What are the first two bytes of evidence e1?");
        wait_for_chat(controller);
        const auto& messages = controller.state().messages;
        const auto* answer = resume ? "Continuing from the evidence read at offset 0." : "e1 at offset 0 starts with 4d5a.";
        const auto user_turns = std::ranges::count(messages, "user", &cymcp::ChatMessage::role);
        if (messages.empty() || user_turns != (resume ? 2 : 1) || messages.back().markdown != answer) {
            throw std::runtime_error("The model response was not grounded in the MCP result");
        }
        if (!controller.state().storage_error.empty()) throw std::runtime_error(controller.state().storage_error);
        const auto saved = cybinarylab::app::read_chat_history(directory);
        if (saved.entries.size() != (mode == "new" ? 2u : 1u)) throw std::runtime_error("Chat was not saved after the turn");
        render_chat(controller);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
