#include "update_service.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cymcp/process.hpp>

#include <fstream>
#include <future>
#include <vector>
#endif

#include <stdexcept>

namespace cybinarylab::app {
namespace fs = std::filesystem;

#ifdef _WIN32
namespace {

using namespace std::chrono_literals;
using cymcp::Json;
constexpr auto app_id = "mrmybal.cybinarylab";

struct CloseHandleOnExit {
    void operator()(HANDLE handle) const noexcept { CloseHandle(handle); }
};
using Handle = std::unique_ptr<void, CloseHandleOnExit>;

std::wstring quote_argument(std::wstring_view argument) {
    std::wstring result = L"\"";
    std::size_t slashes = 0;
    for (const wchar_t character : argument) {
        if (character == L'\\') {
            ++slashes;
            continue;
        }
        result.append(character == L'"' ? 2 * slashes + 1 : slashes, L'\\');
        result += character;
        slashes = 0;
    }
    result.append(2 * slashes, L'\\');
    return result + L'"';
}

// CyInstaller moves its UI out of the install directory before updating. Watch the job
// across that handoff. The job does not kill its children when CyBinaryLab closes.
Handle launch_window(const fs::path& executable, const std::vector<std::wstring>& arguments) {
    auto command = quote_argument(executable.native());
    for (const auto& argument : arguments) command += L" " + quote_argument(argument);
    Handle job(CreateJobObjectW(nullptr, nullptr));
    if (!job) throw std::runtime_error("Unable to start the CyInstaller window.");
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, FALSE,
        CREATE_SUSPENDED | CREATE_NEW_PROCESS_GROUP | CREATE_NO_WINDOW, nullptr,
        executable.parent_path().c_str(), &startup, &child)) {
        throw std::runtime_error("Unable to start the CyInstaller window.");
    }
    Handle process(child.hProcess), thread(child.hThread);
    if (!AssignProcessToJobObject(job.get(), process.get()) || ResumeThread(thread.get()) == DWORD(-1)) {
        TerminateProcess(process.get(), 1);
        throw std::runtime_error("Unable to start the CyInstaller window.");
    }
    return job;
}

Json run_engine(const fs::path& executable, std::vector<std::string> arguments, cymcp::Cancellation cancellation) {
    arguments.insert(arguments.begin(), "--json");
    cymcp::ProcessOptions options;
    options.executable = executable;
    options.cwd = executable.parent_path();
    options.arguments = std::move(arguments);
    options.max_line_bytes = 1024 * 1024;
    options.max_queue_bytes = 2 * 1024 * 1024;
    cancellation.deadline = cymcp::Clock::now() + 45s;
    cymcp::Process process(options);
    process.close_input();
    Json result;
    cymcp::ProcessLine line;
    while (process.next(line, cancellation)) {
        if (line.stderr_stream) continue;
        auto event = Json::parse(line.text, nullptr, false);
        if (event.is_object() && event.value("type", "") == "result") result = std::move(event);
    }
    const auto status = process.wait(cancellation);
    if (result.is_null() || result.value("code", -1) != status) {
        throw std::runtime_error("CyInstaller did not return a valid result.");
    }
    return result;
}

} // namespace

struct UpdateService::State {
    enum class Command { startup, confirm, check };
    fs::path engine, window;
    std::future<Json> result;
    cymcp::Cancellation cancellation;
    Handle window_job;
    Command command = Command::startup;
    bool managed = false;
    bool incomplete = false;
    bool automatic = false;

    ~State() { cancellation.cancel(); }

    void run(Command next, std::vector<std::string> arguments) {
        command = next;
        result = std::async(std::launch::async, run_engine, engine, std::move(arguments), cancellation.child());
    }
};

UpdateService::UpdateService(const fs::path& executable_directory, bool automatic, bool enabled)
    : state_(std::make_unique<State>()) {
    if (!enabled || executable_directory.empty()) return;
    auto bin = executable_directory.lexically_normal();
    if (!bin.has_filename()) bin = bin.parent_path();
    if (bin.filename() != L"bin") return;
    const auto root = bin.parent_path();
    const auto metadata = root / "_cyinstall";
    std::error_code error;
    if (!fs::exists(metadata, error)) return;
    state_->incomplete = true;
    state_->engine = metadata / "cyinstall.exe";
    state_->window = metadata / "cyinstall-ui.exe";
    if (!fs::is_regular_file(state_->engine, error) || !fs::is_regular_file(state_->window, error)) return;
    std::ifstream receipt(metadata / "app-install.json"), manifest(metadata / "cyinstaller.json");
    const auto installed = Json::parse(receipt, nullptr, false);
    const auto settings = Json::parse(manifest, nullptr, false);
    try {
        if (!installed.is_object() || installed.value("app_id", "") != app_id) return;
        const auto registered = installed.value("install_dir", std::string{});
        if (!fs::equivalent(fs::path(std::u8string(registered.begin(), registered.end())), root, error) ||
            !settings.is_object() || settings.at("app").value("id", "") != app_id) return;
        const bool confirm = settings.value("update", Json::object()).value("confirm_startup", false);
        state_->managed = true;
        state_->incomplete = false;
        state_->automatic = automatic;
        if (confirm) state_->run(State::Command::startup, {"startup"});
        else if (automatic) state_->run(State::Command::check, {"check", "--auto"});
    } catch (const Json::exception&) {
        // An invalid installation marker requires repair by the setup.
    }
}

bool UpdateService::busy() const noexcept { return state_->result.valid() || static_cast<bool>(state_->window_job); }

std::optional<UpdateNotice> UpdateService::poll() {
    auto& state = *state_;
    if (state.window_job) {
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION info{};
        if (QueryInformationJobObject(state.window_job.get(), JobObjectBasicAccountingInformation, &info, sizeof(info), nullptr)
            && info.ActiveProcesses == 0) state.window_job.reset();
    }
    if (!state.result.valid() || state.result.wait_for(0s) != std::future_status::ready) return std::nullopt;
    using Kind = UpdateNotice::Kind;
    try {
        const auto result = state.result.get();
        const auto code = result.at("code").get<int>();
        if (state.command == State::Command::startup && code == 103) return UpdateNotice{Kind::recovery, {}};
        if (state.command == State::Command::check && (code == 100 || code == 102)) {
            return UpdateNotice{code == 100 ? Kind::available : Kind::ready, result.value("latest_version", "")};
        }
        if (code != 0) return UpdateNotice{Kind::error, result.value("message", "CyInstaller failed.")};
        if (state.command == State::Command::startup) state.run(State::Command::confirm, {"confirm"});
        else if (state.command == State::Command::confirm && state.automatic) state.run(State::Command::check, {"check", "--auto"});
    } catch (const std::exception& error) {
        return UpdateNotice{Kind::error, cymcp::redact_error_message(error.what())};
    }
    return std::nullopt;
}

void UpdateService::open_window(bool recovery, const fs::path& primary, const fs::path& comparison) {
    auto& state = *state_;
    if (busy()) throw std::runtime_error("A CyInstaller operation is already running.");
    if (!state.managed) {
        throw std::runtime_error(state.incomplete ? "Repair this installation with the CyInstaller setup."
            : "Install CyBinaryLab with the CyInstaller setup to check for updates.");
    }
    std::vector<std::wstring> args{recovery ? L"startup" : L"update"};
    if (!recovery) args.push_back(L"ui");
    args.insert(args.end(), {L"--wait-pid", std::to_wstring(GetCurrentProcessId()), L"--relaunch"});
    if (!primary.empty()) {
        auto reopen = quote_argument(fs::absolute(primary).native());
        if (!comparison.empty()) reopen += L" " + quote_argument(fs::absolute(comparison).native());
        args.insert(args.end(), {L"--relaunch-args", std::move(reopen)});
    }
    state.window_job = launch_window(state.window, args);
}

#else
struct UpdateService::State {};
UpdateService::UpdateService(const fs::path&, bool, bool) : state_(std::make_unique<State>()) {}
bool UpdateService::busy() const noexcept { return false; }
std::optional<UpdateNotice> UpdateService::poll() { return std::nullopt; }
void UpdateService::open_window(bool, const fs::path&, const fs::path&) {}
#endif

UpdateService::~UpdateService() = default;

} // namespace cybinarylab::app
