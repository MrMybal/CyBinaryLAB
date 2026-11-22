#include "session.hpp"
#ifdef CYBINARYLAB_APP_WITH_CHAT
#include "evidence_chat.hpp"
#endif

#include <cyui/Core.h>
#include <cymcp/core.hpp>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <iostream>
#include <mutex>

namespace {

using namespace cybinarylab;
using cybinarylab::app::Session;
namespace fs = std::filesystem;

#ifdef CYBINARYLAB_DESKTOP_SMOKE
constexpr bool smoke_test = true;
#else
constexpr bool smoke_test = false;
#endif

fs::path from_utf8(std::string_view text) { return fs::path(std::u8string(text.begin(), text.end())); }

#ifdef CYBINARYLAB_APP_WITH_CHAT
fs::path chat_history_root() {
#ifdef _WIN32
    if (const auto* local = SDL_getenv("LOCALAPPDATA"); local && *local) {
        return from_utf8(local) / "CyLabs" / "CyBinaryLab" / "chat";
    }
#endif
    const std::unique_ptr<char, decltype(&SDL_free)> pref(SDL_GetPrefPath("CyLabs", "CyBinaryLab"), SDL_free);
    return pref ? from_utf8(pref.get()) / "chat" : fs::path{};
}
#endif

std::string tr(const char* english) {
    return cyui::tr((std::string("cybinarylab.app.") + english).c_str(), english);
}

std::string label(const char* english) {
    return cyui::trLabel((std::string("cybinarylab.app.") + english).c_str(), english);
}

void translations() {
    ui::register_translations();
#ifdef CYBINARYLAB_APP_WITH_CHAT
    app::register_chat_translations();
#endif
    cyui::registerTranslations("fr", {
        {"cybinarylab.app.AI Chat", "Chat IA"},
        {"cybinarylab.app.Analysis", "Analyse"},
        {"cybinarylab.app.Analyze", "Analyser"},
        {"cybinarylab.app.Bit", "Bit"},
        {"cybinarylab.app.Bit-plane statistics", "Statistiques par plan de bits"},
        {"cybinarylab.app.Block size", "Taille de bloc"},
        {"cybinarylab.app.Cancel", "Annuler"},
        {"cybinarylab.app.Cancel analysis", "Annuler l’analyse"},
        {"cybinarylab.app.Channel index", "Index du canal"},
        {"cybinarylab.app.Close comparison", "Fermer la comparaison"},
        {"cybinarylab.app.Compare with file…", "Comparer avec un fichier…"},
        {"cybinarylab.app.Comparison", "Comparaison"},
        {"cybinarylab.app.Copy client configuration", "Copier la configuration client"},
        {"cybinarylab.app.File", "Fichier"},
        {"cybinarylab.app.Files", "Fichiers"},
        {"cybinarylab.app.Fragment recovery", "Carving fragmenté"},
        {"cybinarylab.app.Fragment results appear under Artifacts.", "Les reconstructions s’affichent dans Artefacts."},
        {"cybinarylab.app.Help", "Aide"},
        {"cybinarylab.app.Language", "Langue"},
        {"cybinarylab.app.Length", "Longueur"},
        {"cybinarylab.app.MCP configuration copied", "Configuration MCP copiée"},
        {"cybinarylab.app.Open file…", "Ouvrir un fichier…"},
        {"cybinarylab.app.Quit", "Quitter"},
        {"cybinarylab.app.Recover", "Reconstruire"},
        {"cybinarylab.app.Results appear under Triage.", "Les résultats s’affichent dans Triage."},
        {"cybinarylab.app.Start offset", "Offset de départ"},
        {"cybinarylab.app.Theme", "Thème"},
        {"cybinarylab.app.The first block must contain a supported file header.", "Le premier bloc doit contenir un en-tête de fichier pris en charge."},
        {"cybinarylab.app.Use selected range", "Utiliser la plage sélectionnée"},
        {"cybinarylab.app.User manual", "Manuel utilisateur"},
        {"cybinarylab.app.User manual is missing from this installation.", "Le manuel utilisateur est absent de cette installation."},
        {"cybinarylab.app.View", "Affichage"},
    });
}

void sdl_check(bool ok) {
    if (!ok) throw std::runtime_error(SDL_GetError());
}

class Desktop {
public:
    void open(bool hidden = false) {
        sdl_check(SDL_Init(SDL_INIT_VIDEO));
        const auto flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (hidden ? SDL_WINDOW_HIDDEN : 0);
        window = SDL_CreateWindow("CyBinaryLab", 1120, 780, flags);
        sdl_check(window != nullptr);
        SDL_SetWindowMinimumSize(window, 640, 420);
        renderer = SDL_CreateRenderer(window, nullptr);
        sdl_check(renderer != nullptr);
        SDL_SetRenderVSync(renderer, hidden ? 0 : 1);
        ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;
        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        sdl_check(ImGui_ImplSDL3_InitForSDLRenderer(window, renderer));
        platform_ready_ = true;
        sdl_check(ImGui_ImplSDLRenderer3_Init(renderer));
        renderer_ready_ = true;
        cyui::Config config;
        config.dpiScale = scale();
        cyui::apply(config);
        cyui::loadFonts();
        translations();
    }

    ~Desktop() {
        if (renderer_ready_) ImGui_ImplSDLRenderer3_Shutdown();
        if (platform_ready_) ImGui_ImplSDL3_Shutdown();
        if (ImGui::GetCurrentContext()) ImGui::DestroyContext();
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
    }

    float scale() const {
#ifdef __APPLE__
        return 1.0f;
#else
        return std::max(1.0f, SDL_GetWindowDisplayScale(window));
#endif
    }

    void begin() const {
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
    }

    void render() const {
        cyui::renderNotifications();
        ImGui::Render();
        const auto color = cyui::vec(cyui::palette().bg0);
        SDL_SetRenderDrawColorFloat(renderer, color.x, color.y, color.z, 1);
        sdl_check(SDL_RenderClear(renderer));
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        sdl_check(SDL_RenderPresent(renderer));
    }

    SDL_Window* window{};
    SDL_Renderer* renderer{};

private:
    bool platform_ready_{};
    bool renderer_ready_{};
};

void open_file(Session& session, const fs::path& path, bool comparison = false) {
    try {
        session.open(path, comparison);
    } catch (const std::exception& error) {
        session.report_error(error.what());
    }
}

class FileDialog {
public:
    void open(SDL_Window* window, bool comparison) {
        if (pending_) return;
        pending_ = std::make_shared<Reply>();
        pending_->comparison = comparison;
        SDL_ShowOpenFileDialog(receive, new std::shared_ptr<Reply>(pending_), window, nullptr, 0, nullptr, false);
    }

    void poll(Session& session) {
        if (!pending_) return;
        const auto reply = pending_;
        const std::lock_guard lock(reply->mutex);
        if (!reply->ready) return;
        pending_.reset();
        if (!reply->error.empty()) session.report_error(reply->error);
        else if (reply->path) open_file(session, *reply->path, reply->comparison);
    }

private:
    struct Reply {
        std::mutex mutex;
        std::optional<fs::path> path;
        std::string error;
        bool ready{};
        bool comparison{};
    };

    static void SDLCALL receive(void* handle, const char* const* files, int) {
        const std::unique_ptr<std::shared_ptr<Reply>> owner(static_cast<std::shared_ptr<Reply>*>(handle));
        auto& reply = **owner;
        const std::lock_guard lock(reply.mutex);
        try {
            if (!files) reply.error = SDL_GetError();
            else if (*files) reply.path = from_utf8(*files);
        } catch (const std::exception& error) {
            reply.error = error.what();
        }
        reply.ready = true;
    }

    std::shared_ptr<Reply> pending_;
};

void copy_mcp_config(Session& session) {
    try {
        const auto* directory = SDL_GetBasePath();
        sdl_check(directory != nullptr);
#ifdef _WIN32
        constexpr auto executable = "cybinarylab-mcp.exe";
#else
        constexpr auto executable = "cybinarylab-mcp";
#endif
        const auto command = from_utf8(directory) / executable;
        if (!fs::is_regular_file(command)) throw std::runtime_error("Could not find the MCP server next to CyBinaryLab");
        auto args = cymcp::Json::array({"--file", cymcp::path_utf8(session.source().path)});
        if (session.comparison().bytes) {
            args.push_back("--file");
            args.push_back(cymcp::path_utf8(session.comparison().path));
        }
        const cymcp::Json config{{"mcpServers", {{"cybinarylab", {{"command", cymcp::path_utf8(command)}, {"args", args}}}}}};
        sdl_check(SDL_SetClipboardText(config.dump(2).c_str()));
        cyui::notify(tr("MCP configuration copied").c_str(), cyui::Tone::success);
    } catch (const std::exception& error) {
        session.report_error(error.what());
    }
}

void open_manual(Session& session) {
    try {
        const auto* directory = SDL_GetBasePath();
        sdl_check(directory != nullptr);
        const auto manual = from_utf8(directory) / "Documentation" / "Documentation.html";
        if (!fs::is_regular_file(manual)) {
            throw std::runtime_error(tr("User manual is missing from this installation."));
        }
        const auto path = manual.generic_u8string();
        std::string url = path.starts_with(u8"//") ? "file:" : path.starts_with(u8"/") ? "file://" : "file:///";
        constexpr std::string_view url_chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~/:";
        constexpr std::string_view digits = "0123456789ABCDEF";
        for (const auto byte : path) {
            if (url_chars.find(static_cast<char>(byte)) != std::string_view::npos) {
                url.push_back(static_cast<char>(byte));
            } else {
                url.push_back('%');
                url.push_back(digits[byte >> 4]);
                url.push_back(digits[byte & 0x0f]);
            }
        }
        url += cyui::locale() == "fr" ? "#/fr/overview" : "#/en/overview";
        sdl_check(SDL_OpenURL(url.c_str()));
    } catch (const std::exception& error) {
        session.report_error(error.what());
    }
}

struct Controls {
    std::uint32_t channel{};
    int bit{};
    bool use_selection{};
    app::RecoveryRequest recovery{{}, 512};
#ifdef CYBINARYLAB_APP_WITH_CHAT
    app::EvidenceChat chat;
#endif
};

void dialogs(Session& session, const ui::WorkspaceState& workspace, Controls& controls) {
    const auto samples_title = label("Bit-plane statistics");
    if (ImGui::BeginPopupModal(samples_title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::SetNextItemWidth(cyui::dp(156));
        ImGui::InputScalar(label("Channel index").c_str(), ImGuiDataType_U32, &controls.channel);
        ImGui::SetNextItemWidth(cyui::dp(156));
        ImGui::SliderInt(label("Bit").c_str(), &controls.bit, 0, 15);
        const auto selection = workspace.selection();
        if (selection) ImGui::Checkbox(label("Use selected range").c_str(), &controls.use_selection);
        cyui::textDim("%s", tr("Results appear under Triage.").c_str());
        const auto range = controls.use_selection && selection ? *selection : session.source().bytes->extent();
        const auto action = cyui::modalButtons(label("Analyze").c_str(), label("Cancel").c_str());
        if (action == 1) session.submit(app::SampleRequest{range, controls.channel, static_cast<std::uint8_t>(controls.bit)});
        ImGui::EndPopup();
    }
    const auto recovery_title = label("Fragment recovery");
    if (ImGui::BeginPopupModal(recovery_title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::SetNextItemWidth(cyui::dp(156));
        ImGui::InputScalar(label("Start offset").c_str(), ImGuiDataType_U64, &controls.recovery.area.offset);
        ImGui::SetNextItemWidth(cyui::dp(156));
        ImGui::InputScalar(label("Length").c_str(), ImGuiDataType_U64, &controls.recovery.area.length);
        ImGui::SetNextItemWidth(cyui::dp(156));
        ImGui::InputScalar(label("Block size").c_str(), ImGuiDataType_U64, &controls.recovery.block_size);
        cyui::textDim("%s", tr("The first block must contain a supported file header.").c_str());
        cyui::textDim("%s", tr("Fragment results appear under Artifacts.").c_str());
        const auto action = cyui::modalButtons(label("Recover").c_str(), label("Cancel").c_str());
        if (action == 1) session.submit(controls.recovery);
        ImGui::EndPopup();
    }
}

void draw_files(Desktop& desktop, Session& session, ui::WorkspaceState& workspace, FileDialog& picker) {
    if (session.source().bytes) {
        const auto name = cymcp::path_utf8(session.source().path.filename());
        cyui::sectionTitle(name.c_str());
        if (session.comparison().bytes) {
            cyui::textDim("%s · %s", tr("Comparison").c_str(), cymcp::path_utf8(session.comparison().path.filename()).c_str());
        }
        if (session.view().busy && cyui::button(label("Cancel analysis").c_str())) session.cancel();
    } else if (cyui::primaryButton(label("Open file…").c_str())) picker.open(desktop.window, false);
    session.submit(ui::draw_workspace("evidence", workspace, session.view()));
}

void draw(Desktop& desktop, Session& session, ui::WorkspaceState& workspace, FileDialog& picker,
    Controls& controls, bool& done) {
    const auto* screen = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(screen->WorkPos);
    ImGui::SetNextWindowSize(screen->WorkSize);
    bool bit_dialog = false, fragment_dialog = false;
    ImGui::Begin("CyBinaryLab", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove
        | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar);
    if (ImGui::BeginMenuBar()) {
        const auto view = session.view();
        if (ImGui::BeginMenu(label("File").c_str())) {
            if (ImGui::MenuItem(label("Open file…").c_str(), "Ctrl+O")) picker.open(desktop.window, false);
            if (ImGui::MenuItem(label("Compare with file…").c_str())) picker.open(desktop.window, true);
            if (ImGui::MenuItem(label("Close comparison").c_str(), nullptr, false, view.comparison_available)) session.clear_comparison();
            if (ImGui::MenuItem(label("Quit").c_str())) done = true;
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(label("Analysis").c_str())) {
            const bool enabled = view.source && view.source->size() != 0 && !view.busy;
            bit_dialog = ImGui::MenuItem(label("Bit-plane statistics").c_str(), nullptr, false, enabled);
            fragment_dialog = ImGui::MenuItem(label("Fragment recovery").c_str(), nullptr, false, enabled);
            if (ImGui::MenuItem(label("Cancel analysis").c_str(), nullptr, false, view.busy)) session.cancel();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(label("View").c_str())) {
            if (ImGui::BeginMenu(label("Language").c_str())) {
                if (ImGui::MenuItem("English", nullptr, cyui::locale() == "en")) cyui::setLocale("en");
                if (ImGui::MenuItem("Français", nullptr, cyui::locale() == "fr")) cyui::setLocale("fr");
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu(label("Theme").c_str())) {
                for (const auto& theme : cyui::builtInThemes()) {
                    if (ImGui::MenuItem(theme.name.c_str(), nullptr, cyui::currentThemeKey() == theme.key)) {
                        cyui::setTheme(theme.key.c_str());
                    }
                }
                ImGui::EndMenu();
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("MCP")) {
            if (ImGui::MenuItem(label("Copy client configuration").c_str(), nullptr, false, view.source != nullptr)) copy_mcp_config(session);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(label("Help").c_str())) {
            if (ImGui::MenuItem(label("User manual").c_str(), "F1")) open_manual(session);
            ImGui::EndMenu();
        }
        ImGui::EndMenuBar();
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O)) picker.open(desktop.window, false);
    if (ImGui::Shortcut(ImGuiKey_F1)) open_manual(session);
    if (bit_dialog) ImGui::OpenPopup(label("Bit-plane statistics").c_str());
    if (fragment_dialog) {
        const auto size = session.source().bytes->size();
        const auto selection = workspace.selection();
        const auto start = selection && selection->offset < size ? selection->offset : 0;
        controls.recovery.area = {start, std::min<Offset>(32 * 1024, size - start)};
        ImGui::OpenPopup(label("Fragment recovery").c_str());
    }
    dialogs(session, workspace, controls);

#ifdef CYBINARYLAB_APP_WITH_CHAT
    controls.chat.poll(session);
    if (ImGui::BeginTabBar("workspace tabs")) {
        if (ImGui::BeginTabItem(label("Files").c_str())) {
            draw_files(desktop, session, workspace, picker);
            ImGui::EndTabItem();
        }
        const auto flags = smoke_test ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
        if (ImGui::BeginTabItem(label("AI Chat").c_str(), nullptr, flags)) {
            controls.chat.draw(session);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
#else
    draw_files(desktop, session, workspace, picker);
#endif
    ImGui::End();
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc > 1 && std::string_view(argv[1]) == "--help") {
            std::cout << "Usage: CyBinaryLab [PRIMARY_FILE [COMPARISON_FILE]]\n";
            return 0;
        }
        if (argc > 3) throw std::runtime_error("Expected up to two evidence files. See --help.");
        Desktop desktop;
        desktop.open(smoke_test);
        Session session;
        if (argc >= 2) open_file(session, from_utf8(argv[1]));
        if (argc >= 3) open_file(session, from_utf8(argv[2]), true);
        ui::WorkspaceState workspace;
        FileDialog picker;
        Controls controls;
#ifdef CYBINARYLAB_APP_WITH_CHAT
        if constexpr (!smoke_test) controls.chat.set_history_root(chat_history_root());
#endif
        bool done = false;
        int frames = 0;
        if constexpr (smoke_test) {
            if (!session.source().bytes) throw std::runtime_error("Desktop test requires a fixture");
            session.submit(ui::AnalyzeRequest{ui::AnalysisKind::triage, session.source().bytes->extent()});
        }
        while (!done) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                ImGui_ImplSDL3_ProcessEvent(&event);
                if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) done = true;
                if (event.type == SDL_EVENT_DROP_FILE && event.drop.data) open_file(session, from_utf8(event.drop.data));
                if (event.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) cyui::applyDpi(desktop.scale());
            }
            if (done) break;
            picker.poll(session);
            session.poll();
            desktop.begin();
            draw(desktop, session, workspace, picker, controls, done);
            desktop.render();
            if constexpr (smoke_test) {
                if (++frames >= 4 && !session.view().busy) {
                    return session.view().entropy && !session.view().entropy->empty()
                        && ImGui::GetDrawData()->TotalVtxCount > 0 ? 0 : 2;
                }
                SDL_Delay(1);
            }
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        if constexpr (!smoke_test) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "CyBinaryLab", error.what(), nullptr);
        return 1;
    }
    return 0;
}
