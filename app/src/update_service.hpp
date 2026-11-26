#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace cybinarylab::app {

struct UpdateNotice {
    enum class Kind { available, ready, recovery, error };
    Kind kind;
    std::string detail;
};

// The desktop supplies its executable directory. CyInstaller owns all update operations.
class UpdateService {
public:
    UpdateService(const std::filesystem::path& executable_directory, bool automatic, bool enabled = true);
    ~UpdateService();

    [[nodiscard]] bool busy() const noexcept;
    // Call after the first successful frame, and on subsequent frames.
    [[nodiscard]] std::optional<UpdateNotice> poll();
    void open_window(bool recovery, const std::filesystem::path& primary, const std::filesystem::path& comparison);

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace cybinarylab::app
