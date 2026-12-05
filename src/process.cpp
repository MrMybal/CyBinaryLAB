#include "process.hpp"
#include "detail.hpp"

#if defined(__ANDROID__) && __ANDROID_API__ < 28
// posix_spawn is unavailable below API 28. Native analysis and the embedded VM
// remain usable; only an explicitly configured external backend is unsupported.
namespace cybinarylab::detail {
int run_process(const std::filesystem::path&, std::span<const std::filesystem::path>,
    const std::filesystem::path&, const std::filesystem::path&,
    std::chrono::milliseconds, Offset, std::stop_token stop) {
    check_stop(stop);
    throw Error(ErrorCode::unsupported, "External process backends require Android API 28 or newer");
}
} // namespace cybinarylab::detail
#else

#include <thread>
#include <utility>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace cybinarylab::detail {
namespace {

namespace fs = std::filesystem;

void check_output(const fs::path& path, Offset limit) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    require(error || size <= limit, ErrorCode::limit_exceeded, "Backend output limit exceeded");
}

void check_process(const fs::path& output, const fs::path& errors,
    std::chrono::steady_clock::time_point start, std::chrono::milliseconds timeout, Offset max_output,
    std::stop_token stop) {
    check_stop(stop);
    require(std::chrono::steady_clock::now() - start < timeout, ErrorCode::timeout, "Backend timed out");
    check_output(output, max_output);
    check_output(errors, max_output);
}

#ifdef _WIN32
class Handle {
public:
    explicit Handle(HANDLE value) : value_(value) {}
    ~Handle() { if (value_ && value_ != INVALID_HANDLE_VALUE) CloseHandle(value_); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    [[nodiscard]] HANDLE get() const noexcept { return value_; }
    [[nodiscard]] bool valid() const noexcept { return value_ && value_ != INVALID_HANDLE_VALUE; }

private:
    HANDLE value_;
};

class InheritedHandles {
public:
    explicit InheritedHandles(std::span<HANDLE> handles) {
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        require(size != 0, ErrorCode::io, "Cannot size Windows process attributes");
        storage_.resize(size);
        auto* list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage_.data());
        require(InitializeProcThreadAttributeList(list, 1, 0, &size) != FALSE,
            ErrorCode::io, "Cannot initialize Windows process attributes");
        if (!UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                handles.data(), handles.size_bytes(), nullptr, nullptr)) {
            DeleteProcThreadAttributeList(list);
            throw Error(ErrorCode::io, "Cannot set child standard handles");
        }
        list_ = list;
    }
    ~InheritedHandles() { DeleteProcThreadAttributeList(list_); }
    InheritedHandles(const InheritedHandles&) = delete;
    InheritedHandles& operator=(const InheritedHandles&) = delete;
    [[nodiscard]] LPPROC_THREAD_ATTRIBUTE_LIST get() const noexcept { return list_; }

private:
    std::vector<std::byte> storage_;
    LPPROC_THREAD_ATTRIBUTE_LIST list_{};
};

std::wstring quote_argument(std::wstring_view value) {
    std::wstring result(1, L'"');
    std::size_t slashes = 0;
    for (const auto c : value) {
        if (c == L'\\') {
            ++slashes;
            continue;
        }
        result.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        result.push_back(c);
        slashes = 0;
    }
    result.append(slashes * 2, L'\\');
    result.push_back(L'"');
    return result;
}

#else
class FileActions {
public:
    FileActions() {
        require(posix_spawn_file_actions_init(&actions_) == 0, ErrorCode::io, "Cannot initialize process I/O");
    }
    ~FileActions() { posix_spawn_file_actions_destroy(&actions_); }
    FileActions(const FileActions&) = delete;
    FileActions& operator=(const FileActions&) = delete;
    posix_spawn_file_actions_t actions_{};
};
#endif

} // namespace

int run_process(const fs::path& executable, std::span<const fs::path> arguments,
    const fs::path& output, const fs::path& errors,
    std::chrono::milliseconds timeout, Offset max_output_bytes, std::stop_token stop) {
    check_stop(stop);
    const auto start = std::chrono::steady_clock::now();
#ifdef _WIN32
    auto command_line = quote_argument(executable.native());
    for (const auto& argument : arguments) {
        command_line += L' ';
        command_line += quote_argument(argument.native());
    }
    SECURITY_ATTRIBUTES security{sizeof(security), nullptr, TRUE};
    Handle input(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &security,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    const auto open_log = [&](const fs::path& path) {
        return CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &security,
            CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, nullptr);
    };
    Handle out(open_log(output));
    Handle err(open_log(errors));
    require(input.valid() && out.valid() && err.valid(), ErrorCode::io, "Cannot open backend standard I/O");
    std::array<HANDLE, 3> handles{input.get(), out.get(), err.get()};
    InheritedHandles inherited(handles);
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = input.get();
    startup.StartupInfo.hStdOutput = out.get();
    startup.StartupInfo.hStdError = err.get();
    startup.lpAttributeList = inherited.get();
    PROCESS_INFORMATION information{};
    require(CreateProcessW(executable.c_str(), command_line.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &startup.StartupInfo, &information)
        != FALSE, ErrorCode::backend_failed, "Cannot start configured backend executable");
    Handle process(information.hProcess);
    Handle thread(information.hThread);
    try {
        for (;;) {
            const auto state = WaitForSingleObject(process.get(), 25);
            if (state == WAIT_OBJECT_0) break;
            require(state == WAIT_TIMEOUT, ErrorCode::io, "Cannot wait for backend process");
            check_process(output, errors, start, timeout, max_output_bytes, stop);
        }
    } catch (...) {
        TerminateProcess(process.get(), 1);
        WaitForSingleObject(process.get(), INFINITE);
        throw;
    }
    DWORD exit_code = 0;
    require(GetExitCodeProcess(process.get(), &exit_code) != FALSE, ErrorCode::io, "Cannot read backend status");
    const auto result = exit_code == 0 ? 0 : 1;
#else
    std::vector<std::string> strings{executable.native()};
    for (const auto& argument : arguments) strings.push_back(argument.native());
    std::vector<char*> argv;
    argv.reserve(strings.size() + 1);
    for (auto& str : strings) argv.push_back(str.data());
    argv.push_back(nullptr);
    FileActions files;
    require(posix_spawn_file_actions_addopen(&files.actions_, STDIN_FILENO, "/dev/null", O_RDONLY, 0) == 0
        && posix_spawn_file_actions_addopen(&files.actions_, STDOUT_FILENO, output.c_str(),
            O_CREAT | O_EXCL | O_WRONLY, 0600) == 0
        && posix_spawn_file_actions_addopen(&files.actions_, STDERR_FILENO, errors.c_str(),
            O_CREAT | O_EXCL | O_WRONLY, 0600) == 0, ErrorCode::io, "Cannot redirect backend process I/O");
    pid_t pid = 0;
    require(posix_spawn(&pid, executable.c_str(), &files.actions_, nullptr, argv.data(), environ) == 0,
        ErrorCode::backend_failed, "Cannot start configured backend executable");
    int status = 0;
    try {
        for (;;) {
            const auto waited = waitpid(pid, &status, WNOHANG);
            if (waited == pid) break;
            require(waited >= 0 || errno == EINTR, ErrorCode::io, "Cannot wait for backend process");
            check_process(output, errors, start, timeout, max_output_bytes, stop);
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
    } catch (...) {
        // If another component reaped the child, avoid sending a signal to a reused PID.
        int discarded = 0;
        auto active = waitpid(pid, &discarded, WNOHANG);
        while (active < 0 && errno == EINTR) active = waitpid(pid, &discarded, WNOHANG);
        if (active == 0) {
            kill(pid, SIGKILL);
            while (waitpid(pid, &discarded, 0) < 0 && errno == EINTR) {}
        }
        throw;
    }
    const auto result = WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : 1;
#endif
    check_process(output, errors, start, timeout, max_output_bytes, stop);
    return result;
}

} // namespace cybinarylab::detail
#endif
