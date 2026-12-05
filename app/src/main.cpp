#include "case_file.hpp"
#include "application_trace.hpp"
#include "session.hpp"
#include "storage_paths.hpp"
#include "update_service.hpp"
#ifdef CYBINARYLAB_APP_WITH_CHAT
#include "evidence_chat.hpp"
#endif

#include <cyui/CyUI.h>
#include <cymcp/core.hpp>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <fstream>
#include <iostream>
#include <mutex>
#include <string_view>

namespace {

using namespace cybinarylab;
using cybinarylab::app::Session;
namespace fs = std::filesystem;

static_assert(std::string_view{CYUI_VERSION} == "1.3.0" && CYUI_VERSION_NUM == 10300,
    "Build the standalone app with CyUI 1.3.0 as documented in app/README.md");

#ifdef CYBINARYLAB_DESKTOP_SMOKE
constexpr bool smoke_test = true;
#else
constexpr bool smoke_test = false;
#endif

constexpr const char* app_version = CYBINARYLAB_APP_VERSION;
constexpr std::size_t max_recent = 8;

fs::path from_utf8(std::string_view text) { return fs::path(std::u8string(text.begin(), text.end())); }

fs::path preferences_root() {
    if (const auto* base = SDL_GetBasePath()) {
        if (const auto portable = app::portable_storage(from_utf8(base))) return portable->config;
    }
#ifdef _WIN32
    if (const auto* local = SDL_getenv("LOCALAPPDATA"); local && *local) {
        return from_utf8(local) / "CyLabs" / "CyBinaryLab";
    }
#endif
    const std::unique_ptr<char, decltype(&SDL_free)> pref(SDL_GetPrefPath("CyLabs", "CyBinaryLab"), SDL_free);
    return pref ? from_utf8(pref.get()) : fs::path{};
}

fs::path evidence_data_root() {
    if (const auto* base = SDL_GetBasePath()) {
        if (const auto portable = app::portable_storage(from_utf8(base))) return portable->data;
    }
    return preferences_root();
}

std::string tr(const char* english) {
    return cyui::tr((std::string("cybinarylab.app.") + english).c_str(), english);
}

std::string tr(const std::string& english) { return tr(english.c_str()); }

std::string label(const char* english) {
    return cyui::trLabel((std::string("cybinarylab.app.") + english).c_str(), english);
}

std::string with_icon(const char* icon, const char* english) {
    return cyui::iconsAvailable() ? std::string(icon) + "  " + label(english) : label(english);
}

void translations() {
    ui::register_translations();
#ifdef CYBINARYLAB_APP_WITH_CHAT
    app::register_chat_translations();
#endif
    app::register_report_translations();
    cyui::registerTranslations("fr", {
        {"cybinarylab.app.AI Chat", "Chat IA"},
        {"cybinarylab.app.ASSISTANT", "ASSISTANT"},
        {"cybinarylab.app.Analysis", "Analyse"},
        {"cybinarylab.app.Analyzing the bit plane", "Analyse du plan de bits"},
        {"cybinarylab.app.Cancel", "Annuler"},
        {"cybinarylab.app.Cancel analysis", "Annuler l’analyse"},
        {"cybinarylab.app.Cancel the running analysis and the queue (Esc)", "Annuler l’analyse en cours et la file d’attente (Échap)"},
        {"cybinarylab.app.Close comparison", "Fermer la comparaison"},
        {"cybinarylab.app.Compare with file…", "Comparer avec un fichier…"},
        {"cybinarylab.app.Compare with another file (Ctrl+Shift+O)", "Comparer avec un autre fichier (Ctrl+Maj+O)"},
        {"cybinarylab.app.Comparing files", "Comparaison des fichiers"},
        {"cybinarylab.app.Comparison", "Comparaison"},
        {"cybinarylab.app.Compute SHA-256", "Calculer le SHA-256"},
        {"cybinarylab.app.Computing SHA-256", "Calcul du SHA-256"},
        {"cybinarylab.app.Copy client configuration", "Copier la configuration client"},
        {"cybinarylab.app.Disassembling", "Désassemblage"},
        {"cybinarylab.app.Drop a file anywhere on the window to open it.", "Déposez un fichier n’importe où sur la fenêtre pour l’ouvrir."},
        {"cybinarylab.app.EVIDENCE FILE", "FICHIER DE PREUVE"},
        {"cybinarylab.app.Exported to", "Exporté vers"},
        {"cybinarylab.app.Export selection…", "Exporter la sélection…"},
        {"cybinarylab.app.Exporting", "Export"},
        {"cybinarylab.app.Extract strings and entropy", "Extraire chaînes et entropie"},
        {"cybinarylab.app.Extracting strings and entropy", "Extraction des chaînes et de l’entropie"},
        {"cybinarylab.app.File", "Fichier"},
        {"cybinarylab.app.Find bytes or text", "Rechercher des octets ou du texte"},
        {"cybinarylab.app.Find… (Ctrl+F)", "Rechercher… (Ctrl+F)"},
        {"cybinarylab.app.Go", "Aller"},
        {"cybinarylab.app.Go to offset…", "Aller à l’offset…"},
        {"cybinarylab.app.Go to offset… (Ctrl+G)", "Aller à l’offset… (Ctrl+G)"},
        {"cybinarylab.app.Help", "Aide"},
        {"cybinarylab.app.Identifying the format", "Identification du format"},
        {"cybinarylab.app.Inspect executable", "Inspecter l’exécutable"},
        {"cybinarylab.app.Inspecting the executable", "Inspection de l’exécutable"},
        {"cybinarylab.app.Inspector", "Inspecteur"},
        {"cybinarylab.app.Language", "Langue"},
        {"cybinarylab.app.MCP configuration copied", "Configuration MCP copiée"},
        {"cybinarylab.app.Check for updates…", "Rechercher des mises à jour…"},
        {"cybinarylab.app.Update available", "Mise à jour disponible"},
        {"cybinarylab.app.Update ready", "Mise à jour prête"},
        {"cybinarylab.app.Updated from", "Mise à jour depuis"},
        {"cybinarylab.app.Repair this installation with the CyInstaller setup.", "Réparez cette installation avec le setup CyInstaller."},
        {"cybinarylab.app.Install CyBinaryLab with the CyInstaller setup to check for updates.", "Installez CyBinaryLab avec le setup CyInstaller pour rechercher les mises à jour."},
        {"cybinarylab.app.Unable to start the CyInstaller window.", "Impossible d’ouvrir la fenêtre CyInstaller."},
        {"cybinarylab.app.A CyInstaller operation is already running.", "Une opération CyInstaller est déjà en cours."},
        {"cybinarylab.app.No recent files", "Aucun fichier récent"},
        {"cybinarylab.app.Not a PE, ELF or Mach-O executable.", "Ce n’est pas un exécutable PE, ELF ou Mach-O."},
        {"cybinarylab.app.Open a file (Ctrl+O)", "Ouvrir un fichier (Ctrl+O)"},
        {"cybinarylab.app.Open an evidence file", "Ouvrez un fichier de preuve"},
        {"cybinarylab.app.Open file…", "Ouvrir un fichier…"},
        {"cybinarylab.app.Open recent", "Ouvrir un fichier récent"},
        {"cybinarylab.app.Quit", "Quitter"},
        {"cybinarylab.app.Recent files", "Fichiers récents"},
        {"cybinarylab.app.Recovering fragments", "Reconstruction des fragments"},
        {"cybinarylab.app.Ready", "Prêt"},
        {"cybinarylab.app.Run full analysis", "Analyse complète"},
        {"cybinarylab.app.Run the full analysis (F5)", "Lancer l’analyse complète (F5)"},
        {"cybinarylab.app.Scan for embedded files", "Rechercher les fichiers intégrés"},
        {"cybinarylab.app.Scanning for embedded files", "Recherche des fichiers intégrés"},
        {"cybinarylab.app.Searching", "Recherche"},
        {"cybinarylab.app.Select a regular file", "Sélectionnez un fichier ordinaire"},
        {"cybinarylab.app.Selection", "Sélection"},
        {"cybinarylab.app.Theme", "Thème"},
        {"cybinarylab.app.The first block of the area holds no PNG, ZIP, BMP or WAV header.", "Le premier bloc de la zone ne contient aucun en-tête PNG, ZIP, BMP ou WAV."},
        {"cybinarylab.app.Identify a file from its bytes, inspect exact ranges, recover embedded artifacts and compare evidence. Everything runs locally.", "Identifiez un fichier à partir de ses octets, inspectez des plages exactes, récupérez les artefacts intégrés et comparez des preuves. Tout s’exécute localement."},
        {"cybinarylab.app.User manual", "Manuel utilisateur"},
        {"cybinarylab.app.User manual is missing from this installation.", "Le manuel utilisateur est absent de cette installation."},
        {"cybinarylab.app.View", "Affichage"},
        {"cybinarylab.app.queued", "en attente"},
        {"cybinarylab.app.of", "sur"},
        {"cybinarylab.app.Bookmark", "Signet"},
        {"cybinarylab.app.Bookmark added", "Signet ajouté"},
        {"cybinarylab.app.Bookmark the selection", "Ajouter la sélection aux signets"},
        {"cybinarylab.app.Compute MD5, SHA-1 and SHA-256", "Calculer MD5, SHA-1 et SHA-256"},
        {"cybinarylab.app.Could not write the report.", "Impossible d’écrire le rapport."},
        {"cybinarylab.app.Export report…", "Exporter le rapport…"},
        {"cybinarylab.app.Read the partition table", "Lire la table de partitions"},
        {"cybinarylab.app.Report exported", "Rapport exporté"},
        {"cybinarylab.app.Rules loaded", "Règles chargées"},
        {"cybinarylab.app.The rule file is larger than 4 MiB.", "Le fichier de règles dépasse 4 Mio."},
        {"cybinarylab.app.YARA rules…", "Règles YARA…"},
        {"cybinarylab.app.Computing digests", "Calcul des empreintes"},
        {"cybinarylab.app.Reading the partition table", "Lecture de la table de partitions"},
        {"cybinarylab.app.Listing the archive", "Lecture du contenu de l’archive"},
        {"cybinarylab.app.Reading the PDF", "Lecture du PDF"},
        {"cybinarylab.app.Reading the file system", "Lecture du système de fichiers"},
        {"cybinarylab.app.Running rules", "Application des règles"},
        {"cybinarylab.app.Reading JPEG coefficients", "Lecture des coefficients JPEG"},
    });
}

void sdl_check(bool ok) {
    if (!ok) throw std::runtime_error(SDL_GetError());
}

// Theme, language and recent files, kept between runs.
struct Settings {
    std::string theme{"navy"};
    std::string locale;
    std::vector<fs::path> recent;

    static fs::path file() {
        const auto root = preferences_root();
        return root.empty() ? fs::path{} : root / "settings.ini";
    }

    void load() {
        if constexpr (smoke_test) return;
        const auto path = file();
        if (path.empty()) return;
        std::ifstream in(path, std::ios::binary);
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const auto equal = line.find('=');
            if (equal == std::string::npos) continue;
            const auto key = line.substr(0, equal);
            const auto value = line.substr(equal + 1);
            if (key == "theme") theme = value;
            else if (key == "locale") locale = value;
            else if (key == "recent" && recent.size() < max_recent && !value.empty()) recent.push_back(from_utf8(value));
        }
    }

    void save() const {
        if constexpr (smoke_test) return;
        const auto path = file();
        if (path.empty()) return;
        std::error_code ignored;
        fs::create_directories(path.parent_path(), ignored);
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << "theme=" << theme << '\n' << "locale=" << locale << '\n';
        for (const auto& entry : recent) out << "recent=" << cymcp::path_utf8(entry) << '\n';
    }

    void remember(const fs::path& path) {
        std::erase(recent, path);
        recent.insert(recent.begin(), path);
        if (recent.size() > max_recent) recent.resize(max_recent);
        save();
    }
};

class Desktop {
public:
    void open(bool hidden = false) {
        sdl_check(SDL_Init(SDL_INIT_VIDEO));
        const auto flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (hidden ? SDL_WINDOW_HIDDEN : 0);
        window = SDL_CreateWindow("CyBinaryLab", 1440, 900, flags);
        sdl_check(window != nullptr);
        SDL_SetWindowMinimumSize(window, 900, 560);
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
    }

    void style(const Settings& settings) const {
        cyui::Config config;
        config.dpiScale = scale();
        bool known = false;
        for (const auto& theme : cyui::builtInThemes()) known = known || theme.key == settings.theme;
        config.themeKey = known ? settings.theme.c_str() : "navy";
        cyui::apply(config);
        cyui::loadFonts();
        translations();
        if (!settings.locale.empty()) cyui::setLocale(settings.locale.c_str());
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
        if (!capture.empty()) {
            // Desktop test only: keeps the last frame for visual review.
            if (auto* pixels = SDL_RenderReadPixels(renderer, nullptr)) {
                if (!SDL_SaveBMP(pixels, capture.c_str())) std::cerr << SDL_GetError() << '\n';
                SDL_DestroySurface(pixels);
            } else {
                std::cerr << SDL_GetError() << '\n';
            }
        }
        sdl_check(SDL_RenderPresent(renderer));
    }

    std::string capture;

    SDL_Window* window{};
    SDL_Renderer* renderer{};

private:
    bool platform_ready_{};
    bool renderer_ready_{};
};

// Native open and save dialogs. SDL answers on another thread; poll() applies the answer.
class FileDialog {
public:
    enum class Purpose { source, comparison, rules, save, report };

    void open(SDL_Window* window, Purpose purpose) {
        if (pending_) return;
        pending_ = std::make_shared<Reply>();
        pending_->purpose = purpose;
        static const SDL_DialogFileFilter rules[]{{"YARA rules", "yar;yara;txt"}, {"All files", "*"}};
        const bool filtered = purpose == Purpose::rules;
        SDL_ShowOpenFileDialog(receive, new std::shared_ptr<Reply>(pending_), window, filtered ? rules : nullptr,
            filtered ? 2 : 0, nullptr, false);
    }

    void save(SDL_Window* window, Purpose purpose, const fs::path& folder, const std::string& name,
        ui::ExportRequest request = {}) {
        if (pending_) return;
        pending_ = std::make_shared<Reply>();
        pending_->purpose = purpose;
        const auto location = cymcp::path_utf8(folder / from_utf8(name));
        pending_->request = std::move(request);
        static const SDL_DialogFileFilter report[]{{"HTML", "html;htm"}};
        const bool html = purpose == Purpose::report;
        SDL_ShowSaveFileDialog(receive, new std::shared_ptr<Reply>(pending_), window, html ? report : nullptr, html ? 1 : 0,
            location.c_str());
    }

    // done(purpose, path, request) runs on the UI thread once the person chose a file.
    template<class Done>
    void poll(Session& session, Done&& done) {
        if (!pending_) return;
        const auto reply = pending_;
        const std::lock_guard lock(reply->mutex);
        if (!reply->ready) return;
        pending_.reset();
        if (!reply->error.empty()) session.report_error(reply->error);
        else if (reply->path) done(reply->purpose, *reply->path, std::move(reply->request));
    }

private:
    struct Reply {
        std::mutex mutex;
        std::optional<fs::path> path;
        std::string error;
        ui::ExportRequest request;
        Purpose purpose{};
        bool ready{};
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

std::string human_size(std::uint64_t bytes) {
    constexpr const char* units[]{"B", "KiB", "MiB", "GiB", "TiB"};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), unit == 0 ? "%.0f %s" : "%.1f %s", value,
        cyui::tr((std::string("cybinarylab.ui.") + units[unit]).c_str(), units[unit]).c_str());
    return buffer;
}

std::string hex(std::uint64_t value) {
    char buffer[24];
    std::snprintf(buffer, sizeof(buffer), "0x%llX", static_cast<unsigned long long>(value));
    return buffer;
}

class App {
public:
    App(Desktop& desktop, Session& session, Settings& settings, app::UpdateService& updates)
        : desktop_(desktop), session_(session), settings_(settings), updates_(updates) {}

    void set_case_root(fs::path root) { case_.set_root(std::move(root)); }

    void poll_updates(bool& done) {
        const auto notice = updates_.poll();
        if (!notice) return;
        using Kind = app::UpdateNotice::Kind;
        switch (notice->kind) {
        case Kind::recovery: done = open_update_window(true); break;
        case Kind::available:
        case Kind::ready: {
            auto title = tr(notice->kind == Kind::available ? "Update available" : "Update ready");
            if (!notice->detail.empty()) title += " (" + notice->detail + ")";
            cyui::notify(title.c_str(), cyui::Tone::info);
            break;
        }
        case Kind::error: session_.report_error(notice->detail); break;
        }
    }

    void open(const fs::path& path, bool comparison = false) {
        try {
            session_.open(path, comparison);
            settings_.remember(fs::absolute(path));
            if (!comparison) chat_page_ = false;
        } catch (const std::exception& error) {
            session_.report_error(error.what());
        }
    }

    void frame(bool& done) {
        picker_.poll(session_, [&](FileDialog::Purpose purpose, const fs::path& path, ui::ExportRequest request) {
            chosen(purpose, path, std::move(request));
        });
        session_.poll();
        if (session_.source_revision() != source_revision_) {
            // A new FileSource may reuse the previous one's address: reset explicitly.
            source_revision_ = session_.source_revision();
            workspace_.forget_source();
            if (session_.source().bytes) case_.open(session_.source());
            pronom_matches_.clear();
            identity_seen_ = 0;
        }
        for (auto& [action, detail] : session_.take_events()) case_.log(std::move(action), std::move(detail));
        if (!case_.error().empty() && case_.error() != case_error_) {
            case_error_ = case_.error();
            cyui::notify(case_error_.c_str(), cyui::Tone::warning, 8.0f);
        }
        if (session_.identity().size() != identity_seen_) {
            identity_seen_ = session_.identity().size();
            match_pronom();
        }
        if (session_.error_serial() != error_serial_) {
            error_serial_ = session_.error_serial();
            if (!session_.error().empty()) cyui::notify(tr(session_.error()).c_str(), cyui::Tone::error, 8.0f);
        }
        if (session_.export_serial() != export_serial_) {
            export_serial_ = session_.export_serial();
            cyui::notify((tr("Exported to") + " " + cymcp::path_utf8(session_.exported().filename())).c_str(),
                cyui::Tone::success, 6.0f);
        }
#ifdef CYBINARYLAB_APP_WITH_CHAT
        chat_.poll(session_);
#endif
        view_ = session_.view();
        source_name_ = session_.source().bytes ? cymcp::path_utf8(session_.source().path.filename()) : std::string{};
        comparison_name_ = session_.comparison().bytes ? cymcp::path_utf8(session_.comparison().path.filename()) : std::string{};
        activity_ = session_.activity().empty() ? std::string{} : tr(session_.activity());
        view_.source_name = source_name_;
        view_.comparison_name = comparison_name_;
        view_.activity = activity_;
        view_.case_file = case_.view();
        view_.pronom = pronom_matches_;

        menu(done);
        shortcuts();
        top_bar();
        status_bar();
        sidebar();
        content();
    }

private:
    bool has_source() const { return view_.source && view_.source->size() != 0; }
    Range scope() const {
        const auto selection = workspace_.selection();
        if (workspace_.scoped() && selection && view_.source->extent().contains(*selection)) return *selection;
        return view_.source->extent();
    }

    void run(ui::AnalysisKind kind) {
        if (has_source() && !view_.busy) session_.submit(ui::AnalyzeRequest{kind, scope()});
    }

    std::string stem() const {
        auto name = source_name_;
        if (const auto dot = name.find_last_of('.'); dot != std::string::npos && dot != 0) name.resize(dot);
        return name.empty() ? std::string("evidence") : name;
    }

    void handle(ui::Request request) {
        if (auto* action = std::get_if<ui::HostAction>(&request)) {
            switch (*action) {
            case ui::HostAction::open_source: picker_.open(desktop_.window, FileDialog::Purpose::source); break;
            case ui::HostAction::open_comparison: picker_.open(desktop_.window, FileDialog::Purpose::comparison); break;
            case ui::HostAction::close_comparison: session_.clear_comparison(); break;
            case ui::HostAction::load_rules: picker_.open(desktop_.window, FileDialog::Purpose::rules); break;
            case ui::HostAction::export_report: export_report(); break;
            }
        } else if (auto* out = std::get_if<ui::ExportRequest>(&request)) {
            const auto name = out->suggested_name;
            picker_.save(desktop_.window, FileDialog::Purpose::save, session_.source().path.parent_path(), name, std::move(*out));
        } else if (auto* bookmark = std::get_if<ui::BookmarkRequest>(&request)) {
            if (!has_source()) return;
            case_.apply(*bookmark);
            if (bookmark->operation == ui::BookmarkRequest::Operation::add) {
                cyui::notify((tr("Bookmark added") + ": " + bookmark->bookmark.label).c_str(), cyui::Tone::success, 3.0f);
            }
        } else if (auto* details = std::get_if<ui::CaseRequest>(&request)) {
            if (has_source()) case_.apply(*details);
        } else {
            session_.submit(std::move(request));
        }
    }

    void export_report() {
        if (!has_source()) return;
        picker_.save(desktop_.window, FileDialog::Purpose::report, session_.source().path.parent_path(), stem() + "_report.html");
    }

    void bookmark_selection() {
        const auto selection = workspace_.selection();
        if (!selection || !has_source()) return;
        handle(ui::BookmarkRequest{ui::BookmarkRequest::Operation::add, 0,
            {*selection, tr("Bookmark") + " " + std::to_string(case_.data().bookmarks.size() + 1), {}}});
    }

    static std::string read_text(const fs::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }

    // A file chosen in a native dialog.
    void chosen(FileDialog::Purpose purpose, const fs::path& path, ui::ExportRequest request) {
        try {
            switch (purpose) {
            case FileDialog::Purpose::source: open(path); break;
            case FileDialog::Purpose::comparison: open(path, true); break;
            case FileDialog::Purpose::save: session_.export_to(std::move(request), path); break;
            case FileDialog::Purpose::rules: {
                if (fs::file_size(path) > (4u << 20)) throw std::runtime_error(tr("The rule file is larger than 4 MiB."));
                auto text = read_text(path);
                workspace_.set_rules(text, cymcp::path_utf8(path.filename()));
                chat_page_ = false;
                const RuleSet check(text); // Report syntax errors now; the editor keeps the text either way.
                cyui::notify((tr("Rules loaded") + ": " + std::to_string(check.size())).c_str(), cyui::Tone::success, 3.0f);
                break;
            }
            case FileDialog::Purpose::report: {
                const auto html = app::build_report({case_.data(), session_.source(), view_, app_version});
                auto staged = path;
                staged += ".part";
                {
                    std::ofstream out(staged, std::ios::binary | std::ios::trunc);
                    out << html;
                    if (!out) throw std::runtime_error(tr("Could not write the report."));
                }
                fs::rename(staged, path);
                case_.log("Report exported", cymcp::path_utf8(path));
                cyui::notify((tr("Report exported") + ": " + cymcp::path_utf8(path.filename())).c_str(), cyui::Tone::success, 6.0f);
                break;
            }
            }
        } catch (const std::exception& error) {
            session_.report_error(error.what());
        }
    }

    void match_pronom() {
        pronom_matches_.clear();
        if (!pronom_) return;
        // Only the main extension of each detected format: secondary ones (.scr for PE) match
        // unrelated PRONOM formats.
        for (const auto& detection : session_.identity()) {
            if (detection.extensions.empty()) continue;
            for (auto& format : pronom_->by_extension(detection.extensions.front())) {
                if (pronom_matches_.size() >= 6) return;
                if (std::ranges::none_of(pronom_matches_, [&](const PronomFormat& known) { return known.puid == format.puid; })) {
                    pronom_matches_.push_back(std::move(format));
                }
            }
        }
    }

public:
    void smoke_open_hex() { workspace_.show(ui::Page::hex); }

    bool smoke_check_hex() const {
        constexpr Range header{0, 4};
        return workspace_.page() == ui::Page::hex && workspace_.selection() == header
            && view_.search && !view_.search->hits.empty() && view_.search->hits.front() == header
            && inspect_integer(*view_.source, header, ByteOrder::little_endian).unsigned_value == 0x04034b50
            && view_.diff && !view_.diff->hunks.empty()
            && std::ranges::any_of(view_.annotations, [&](const HexAnnotation& mark) { return mark.bytes.contains(header); });
    }

    // Desktop test: bookmarks the first bytes and writes the report.
    bool smoke_report(const fs::path& path) {
        workspace_.reveal({0, 2});
        bookmark_selection();
        view_ = session_.view();
        view_.case_file = case_.view();
        view_.pronom = pronom_matches_;
        const auto html = app::build_report({case_.data(), session_.source(), view_, app_version});
        std::ofstream(path, std::ios::binary) << html;
        return case_.data().bookmarks.size() == 1 && html.find("50 4B") != std::string::npos
            && html.find(session_.digests().sha256) != std::string::npos;
    }

    // The bundled PRONOM catalogue, next to the executable or in the installed data folder.
    void load_pronom() {
        const auto* base = SDL_GetBasePath();
        if (!base) return;
        const auto root = from_utf8(base);
        for (const auto& candidate : {root / "pronom", root / ".." / "share" / "CyBinaryLab" / "pronom"}) {
            std::error_code code;
            if (!fs::is_regular_file(candidate / "binary-signature.xml", code)) continue;
            try {
                pronom_.emplace(candidate);
                return;
            } catch (const std::exception&) {
            }
        }
    }

private:

    void export_selection() {
        const auto selection = workspace_.selection();
        if (!selection || !has_source()) return;
        handle(ui::ExportRequest{{*selection}, stem() + "_" + hex(selection->offset) + ".bin"});
    }

    void menu(bool& done) {
        if (!ImGui::BeginMainMenuBar()) return;
        const bool source = has_source();
        if (ImGui::BeginMenu(label("File").c_str())) {
            if (ImGui::MenuItem(label("Open file…").c_str(), "Ctrl+O")) picker_.open(desktop_.window, FileDialog::Purpose::source);
            if (ImGui::BeginMenu(label("Open recent").c_str(), !settings_.recent.empty())) {
                std::optional<fs::path> chosen;
                for (const auto& path : settings_.recent) {
                    const cyui::ScopedID id(cymcp::path_utf8(path).c_str());
                    if (ImGui::MenuItem(cymcp::path_utf8(path.filename()).c_str())) chosen = path;
                    cyui::tooltip(cymcp::path_utf8(path).c_str());
                }
                ImGui::EndMenu();
                if (chosen) open(*chosen);
            }
            ImGui::Separator();
            if (ImGui::MenuItem(label("Compare with file…").c_str(), "Ctrl+Shift+O", false, source)) {
                picker_.open(desktop_.window, FileDialog::Purpose::comparison);
            }
            if (ImGui::MenuItem(label("Close comparison").c_str(), nullptr, false, view_.comparison_available)) {
                session_.clear_comparison();
            }
            ImGui::Separator();
            if (ImGui::MenuItem(label("Export selection…").c_str(), "Ctrl+E", false, source && workspace_.selection())) {
                export_selection();
            }
            if (ImGui::MenuItem(label("Bookmark the selection").c_str(), "Ctrl+B", false, source && workspace_.selection())) {
                bookmark_selection();
            }
            if (ImGui::MenuItem(label("Export report…").c_str(), nullptr, false, source)) export_report();
            ImGui::Separator();
            if (ImGui::MenuItem(label("Quit").c_str(), "Alt+F4")) done = true;
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(label("Analysis").c_str())) {
            const bool enabled = source && !view_.busy;
            if (ImGui::MenuItem(label("Run full analysis").c_str(), "F5", false, enabled)) run(ui::AnalysisKind::full);
            ImGui::Separator();
            if (ImGui::MenuItem(label("Scan for embedded files").c_str(), nullptr, false, enabled)) run(ui::AnalysisKind::signatures);
            if (ImGui::MenuItem(label("Extract strings and entropy").c_str(), nullptr, false, enabled)) run(ui::AnalysisKind::triage);
            if (ImGui::MenuItem(label("Inspect executable").c_str(), nullptr, false, enabled && lief_available())) {
                run(ui::AnalysisKind::executable);
            }
            if (ImGui::MenuItem(label("Compute MD5, SHA-1 and SHA-256").c_str(), nullptr, false, enabled)) {
                session_.submit(ui::AnalyzeRequest{ui::AnalysisKind::hash, view_.source->extent()});
            }
            if (ImGui::MenuItem(label("Read the partition table").c_str(), nullptr, false, enabled)) {
                session_.submit(ui::AnalyzeRequest{ui::AnalysisKind::partitions, view_.source->extent()});
            }
            if (ImGui::MenuItem(label("YARA rules…").c_str(), nullptr, false, source)) {
                workspace_.show(ui::Page::rules);
                chat_page_ = false;
            }
            ImGui::Separator();
            if (ImGui::MenuItem(label("Cancel analysis").c_str(), "Esc", false, view_.busy)) session_.cancel();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(label("Go").c_str(), source)) {
            for (std::size_t i = 0; i < ui::page_count; ++i) {
                const auto page = static_cast<ui::Page>(i);
                char keys[16];
                std::snprintf(keys, sizeof(keys), "Ctrl+%zu", (i + 1) % 10);
                if (ImGui::MenuItem(ui::page_title(page), keys, !chat_page_ && workspace_.page() == page)) {
                    workspace_.show(page);
                    chat_page_ = false;
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem(label("Go to offset…").c_str(), "Ctrl+G")) goto_offset();
            if (ImGui::MenuItem(label("Find bytes or text").c_str(), "Ctrl+F")) find();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(label("View").c_str())) {
            if (ImGui::MenuItem(label("Inspector").c_str(), nullptr, workspace_.inspector_visible())) {
                workspace_.show_inspector(!workspace_.inspector_visible());
            }
            if (ImGui::BeginMenu(label("Language").c_str())) {
                if (ImGui::MenuItem("English", nullptr, cyui::locale() == "en")) set_locale("en");
                if (ImGui::MenuItem("Français", nullptr, cyui::locale() == "fr")) set_locale("fr");
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu(label("Theme").c_str())) {
                for (const auto& theme : cyui::builtInThemes()) {
                    if (ImGui::MenuItem(theme.name.c_str(), nullptr, cyui::currentThemeKey() == theme.key)) {
                        cyui::setTheme(theme.key.c_str());
                        settings_.theme = theme.key;
                        settings_.save();
                    }
                }
                ImGui::EndMenu();
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("MCP")) {
            if (ImGui::MenuItem(label("Copy client configuration").c_str(), nullptr, false, source)) copy_mcp_config(session_);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(label("Help").c_str())) {
            if (ImGui::MenuItem(label("User manual").c_str(), "F1")) open_manual(session_);
            if (ImGui::MenuItem(label("Check for updates…").c_str(), nullptr, false, !updates_.busy())) open_update_window(false);
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }

    bool open_update_window(bool recovery) {
        try {
            updates_.open_window(recovery, session_.source().path, session_.comparison().path);
            return true;
        } catch (const std::exception& error) {
            session_.report_error(error.what());
            return false;
        }
    }

    void set_locale(const char* code) {
        cyui::setLocale(code);
        settings_.locale = code;
        settings_.save();
    }

    void goto_offset() {
        if (!has_source()) return;
        chat_page_ = false;
        workspace_.focus_offset();
    }

    void find() {
        if (!has_source()) return;
        chat_page_ = false;
        workspace_.focus_search();
    }

    void shortcuts() {
        constexpr auto global = ImGuiInputFlags_RouteGlobal;
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O, global)) picker_.open(desktop_.window, FileDialog::Purpose::source);
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_O, global) && has_source()) {
            picker_.open(desktop_.window, FileDialog::Purpose::comparison);
        }
        if (ImGui::Shortcut(ImGuiKey_F1, global)) open_manual(session_);
        if (ImGui::Shortcut(ImGuiKey_F5, global)) run(ui::AnalysisKind::full);
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_G, global)) goto_offset();
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_F, global)) find();
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_E, global)) export_selection();
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_B, global)) bookmark_selection();
        if (view_.busy && ImGui::Shortcut(ImGuiKey_Escape, global)) session_.cancel();
    }

    void top_bar() {
        if (cyui::beginTopBar("##toolbar")) {
            const bool source = has_source();
            if (cyui::iconButton(cyui::icon::openFile, tr("Open a file (Ctrl+O)").c_str())) {
                picker_.open(desktop_.window, FileDialog::Purpose::source);
            }
            ImGui::SameLine();
            {
                const cyui::ScopedDisabled disabled(!source);
                if (cyui::iconButton(cyui::icon::viewAll, tr("Compare with another file (Ctrl+Shift+O)").c_str())) {
                    picker_.open(desktop_.window, FileDialog::Purpose::comparison);
                }
                ImGui::SameLine();
                cyui::toolbarSeparator();
                ImGui::SameLine();
                if (cyui::iconButton(cyui::icon::forward, tr("Go to offset… (Ctrl+G)").c_str())) goto_offset();
                ImGui::SameLine();
                if (cyui::iconButton(cyui::icon::search, tr("Find… (Ctrl+F)").c_str())) find();
                ImGui::SameLine();
                cyui::toolbarSeparator();
                ImGui::SameLine();
                {
                    const cyui::ScopedDisabled busy(view_.busy);
                    if (cyui::iconTextButton(cyui::icon::play, label("Run full analysis").c_str(), cyui::Variant::primary)) {
                        run(ui::AnalysisKind::full);
                    }
                }
                cyui::tooltip(tr("Run the full analysis (F5)").c_str());
            }
            if (view_.busy) {
                ImGui::SameLine();
                if (cyui::iconTextButton(cyui::icon::stop, label("Cancel").c_str(), cyui::Variant::danger)) session_.cancel();
                cyui::tooltip(tr("Cancel the running analysis and the queue (Esc)").c_str());
            }
            if (source) {
                // Evidence identity on the right.
                std::string title = source_name_;
                if (view_.comparison_available) title += "   ↔   " + comparison_name_;
                const auto badge = view_.identity.empty() ? std::string{} : view_.identity.front().format;
                const auto width = ImGui::CalcTextSize(title.c_str()).x + (badge.empty() ? 0.0f
                    : ImGui::CalcTextSize(badge.c_str()).x * 0.8f + cyui::dp(28.0f));
                ImGui::SameLine();
                cyui::alignRight(width);
                if (!badge.empty()) {
                    cyui::badge(badge.c_str(), cyui::Tone::accent);
                    ImGui::SameLine();
                }
                cyui::textDim("%s", title.c_str());
            }
        }
        cyui::endTopBar();
    }

    void status_bar() {
        if (cyui::beginStatusBar("##status")) {
            if (view_.busy) {
                cyui::spinner("status busy", 5.0f);
                ImGui::SameLine();
                cyui::statusText(cyui::Tone::accent, "%s%s", activity_.c_str(),
                    view_.queued ? ("  (+" + std::to_string(view_.queued) + " " + tr("queued") + ")").c_str() : "");
            } else if (!session_.error().empty()) {
                cyui::statusText(cyui::Tone::error, "%s", tr(session_.error()).c_str());
            } else {
                cyui::statusText(cyui::Tone::neutral, "%s", tr("Ready").c_str());
            }
            if (has_source()) {
                std::string right = human_size(view_.source->size());
                if (const auto hovered = workspace_.hovered()) right = hex(*hovered) + "   ·   " + right;
                if (const auto selection = workspace_.selection()) {
                    right = tr("Selection") + " " + hex(selection->offset) + " +" + std::to_string(selection->length)
                        + (workspace_.scoped() ? " ◆" : "") + "   ·   " + right;
                }
                ImGui::SameLine();
                const cyui::ScopedFont small(nullptr, 0.86f);
                cyui::alignRight(ImGui::CalcTextSize(right.c_str()).x);
                cyui::textFaint("%s", right.c_str());
            }
        }
        cyui::endStatusBar();
    }

    void sidebar() {
        if (cyui::beginSidebar("##sidebar", 214.0f)) {
            cyui::sidebarHeader("CyBinaryLab", app_version);
            if (has_source()) {
                cyui::overline(tr("EVIDENCE FILE").c_str(), cyui::palette().textFaint);
                {
                    const cyui::ScopedFont bold(cyui::boldFont());
                    ImGui::PushTextWrapPos(0.0f);
                    ImGui::TextUnformatted(source_name_.c_str());
                    ImGui::PopTextWrapPos();
                }
                cyui::tooltip(cymcp::path_utf8(session_.source().path).c_str());
                cyui::textFaint("%s", human_size(view_.source->size()).c_str());
                if (view_.comparison_available) {
                    cyui::textDim("↔ %s", comparison_name_.c_str());
                    cyui::tooltip(cymcp::path_utf8(session_.comparison().path).c_str());
                }
                cyui::space(4.0f);
            }
            if (ui::draw_navigation(workspace_, view_, !chat_page_)) chat_page_ = false;
#ifdef CYBINARYLAB_APP_WITH_CHAT
            cyui::sidebarGroup(tr("ASSISTANT").c_str());
            if (cyui::sidebarItem(cyui::icon::send, (label("AI Chat") + "##chat").c_str(), chat_page_)) chat_page_ = true;
#endif
        }
        cyui::endSidebar();
    }

    void welcome() {
        const auto avail = ImGui::GetContentRegionAvail();
        const auto width = std::min(avail.x - cyui::dp(48.0f), cyui::dp(560.0f));
        ImGui::SetCursorPos(ImVec2((avail.x - width) * 0.5f + ImGui::GetCursorPosX(), std::max(cyui::dp(32.0f), avail.y * 0.16f)));
        ImGui::BeginGroup();
        cyui::heading(tr("Open an evidence file").c_str(), 1);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
        cyui::textDim("%s", tr("Identify a file from its bytes, inspect exact ranges, recover embedded artifacts and compare evidence. Everything runs locally.").c_str());
        ImGui::PopTextWrapPos();
        cyui::space(10.0f);
        if (cyui::iconTextButton(cyui::icon::openFile, label("Open file…").c_str(), cyui::Variant::primary)) {
            picker_.open(desktop_.window, FileDialog::Purpose::source);
        }
        ImGui::SameLine();
        cyui::kbd("Ctrl+O");
        cyui::space(4.0f);
        cyui::textFaint("%s", tr("Drop a file anywhere on the window to open it.").c_str());
        cyui::space(16.0f);
        cyui::sectionTitle(tr("Recent files").c_str());
        std::optional<fs::path> chosen;
        if (settings_.recent.empty()) cyui::textFaint("%s", tr("No recent files").c_str());
        for (const auto& path : settings_.recent) {
            const cyui::ScopedID id(cymcp::path_utf8(path).c_str());
            const bool exists = fs::is_regular_file(path);
            const cyui::ScopedDisabled disabled(!exists);
            if (ImGui::Selectable((cymcp::path_utf8(path.filename()) + "##recent").c_str(), false, 0, ImVec2(width, 0))) chosen = path;
            ImGui::SameLine(cyui::dp(220.0f));
            cyui::textFaint("%s", cymcp::path_utf8(path.parent_path()).c_str());
        }
        ImGui::EndGroup();
        if (chosen) open(*chosen);
    }

    void content() {
        const auto* screen = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(screen->WorkPos);
        ImGui::SetNextWindowSize(screen->WorkSize);
        const cyui::ScopedVar padding(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        const cyui::ScopedVar border(ImGuiStyleVar_WindowBorderSize, 0.0f);
        const cyui::ScopedVar rounding(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::Begin("CyBinaryLab", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove
            | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
#ifdef CYBINARYLAB_APP_WITH_CHAT
        const auto chat_flags = smoke_test && !smoke_chat_shown_;
        if (chat_page_ || chat_flags) {
            smoke_chat_shown_ = true;
            {
                const cyui::ScopedVar inner(ImGuiStyleVar_WindowPadding, cyui::dp(16.0f, 12.0f));
                if (ImGui::BeginChild("chat", ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding)) chat_.draw(session_);
                ImGui::EndChild();
            }
            ImGui::End();
            return;
        }
#endif
        if (!has_source() && !view_.source) {
            const cyui::ScopedVar inner(ImGuiStyleVar_WindowPadding, cyui::dp(16.0f, 12.0f));
            if (ImGui::BeginChild("welcome", ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding)) welcome();
            ImGui::EndChild();
        } else {
            handle(ui::draw_workspace("evidence", workspace_, view_, {.navigation = false, .inspector = true}));        }
        ImGui::End();
    }

    Desktop& desktop_;
    Session& session_;
    Settings& settings_;
    app::UpdateService& updates_;
    ui::WorkspaceState workspace_;
    ui::WorkspaceData view_;
    FileDialog picker_;
    std::string source_name_;
    std::string comparison_name_;
    std::string activity_;
    std::uint64_t source_revision_{};
    app::CaseStore case_;
    std::string case_error_;
    std::optional<PronomCatalog> pronom_;
    std::vector<PronomFormat> pronom_matches_;
    std::size_t identity_seen_{};
    std::uint64_t error_serial_{};
    std::uint64_t export_serial_{};
    bool chat_page_{};
    bool smoke_chat_shown_{};
#ifdef CYBINARYLAB_APP_WITH_CHAT
public:
    app::EvidenceChat chat_;
#endif
};

} // namespace

int main(int argc, char** argv) {
    app::ApplicationTrace trace;
    CYMCP_INSIGHT_SCOPE("CyBinaryLab/DesktopRun");
    try {
        if (argc > 1 && std::string_view(argv[1]) == "--help") {
            std::cout << "Usage: CyBinaryLab [--version | PRIMARY_FILE [COMPARISON_FILE]]\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--version") {
            std::cout << app_version << '\n';
            return 0;
        }
        std::vector<fs::path> evidence;
        std::optional<std::string> updated_from;
        for (int i = 1; i < argc; ++i) {
            if (std::string_view(argv[i]) == "--cy-updated-from") {
                if (updated_from || i + 1 == argc || !*argv[i + 1]) throw std::runtime_error("Expected the previous version.");
                updated_from = argv[++i];
            } else {
                evidence.push_back(from_utf8(argv[i]));
            }
        }
        if (evidence.size() > 2) throw std::runtime_error("Expected up to two evidence files. See --help.");
        Settings settings;
        settings.load();
        Desktop desktop;
        desktop.open(smoke_test);
        desktop.style(settings);
        const auto* executable_directory = SDL_GetBasePath();
        app::UpdateService updates(executable_directory ? from_utf8(executable_directory) : fs::path{},
            CYBINARYLAB_INSTALLER_AUTO_CHECK != 0, !smoke_test);
        Session session;
        App app(desktop, session, settings, updates);
        app.load_pronom();
        if constexpr (!smoke_test) {
            const auto root = evidence_data_root();
            if (!root.empty()) app.set_case_root(root / "cases");
        }
        if (!evidence.empty()) app.open(evidence.front());
        if (evidence.size() == 2) app.open(evidence.back(), true);
#ifdef CYBINARYLAB_APP_WITH_CHAT
        if constexpr (!smoke_test) {
            const auto root = evidence_data_root();
            app.chat_.set_history_root(root.empty() ? root : root / "chat");
        }
#endif
        if (updated_from) {
            const auto notice = tr("Updated from") + " " + *updated_from + " → " + app_version;
            cyui::notify(notice.c_str(), cyui::Tone::success);
        }
        bool done = false;
        int frames = 0;
        if constexpr (smoke_test) {
            if (!session.source().bytes || !session.comparison().bytes) {
                throw std::runtime_error("Desktop test requires two fixtures");
            }
            const auto extent = session.source().bytes->extent();
            session.submit(ui::AnalyzeRequest{ui::AnalysisKind::full, extent});
            session.submit(ui::HexSearchRequest{extent, parse_hex_pattern("5? ?B ?? 04")});
            if (const auto* path = SDL_getenv("CYBINARYLAB_SMOKE_CAPTURE"); path && *path) desktop.capture = path;
        }
        while (!done) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                ImGui_ImplSDL3_ProcessEvent(&event);
                if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) done = true;
                if (event.type == SDL_EVENT_DROP_FILE && event.drop.data) app.open(from_utf8(event.drop.data));
                if (event.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) cyui::applyDpi(desktop.scale());
            }
            if (done) break;
            desktop.begin();
            app.frame(done);
            desktop.render();
            app.poll_updates(done);
            if constexpr (smoke_test) {
                const auto view = session.view();
                if (frames == 2) app.smoke_open_hex();
                if (++frames >= 4 && !view.busy) {
                    if (!view.entropy || view.entropy->empty() || ImGui::GetDrawData()->TotalVtxCount == 0) return 2;
                    if (!app.smoke_check_hex()) {
                        std::cerr << "Hex view did not preserve the search hit, inspection, diff and annotations\n";
                        return 4;
                    }
                    if (const auto* report = SDL_getenv("CYBINARYLAB_SMOKE_REPORT"); report && *report) {
                        return app.smoke_report(from_utf8(report)) ? 0 : 3;
                    }
                    return 0;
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
