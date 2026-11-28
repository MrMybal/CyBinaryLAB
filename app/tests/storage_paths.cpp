#include "storage_paths.hpp"

#include <chrono>
#include <iostream>

namespace fs = std::filesystem;

int main() {
    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto work = fs::temp_directory_path() / ("cybinarylab-storage-" + std::to_string(unique));
    fs::create_directories(work / "copy-A" / "bin");
    try {
        const auto require = [](bool condition) { if (!condition) throw std::runtime_error("Storage assertion failed"); };
        auto root = work / "copy-A";
        require(!cybinarylab::app::portable_storage(root / "bin"));
        fs::create_directories(root / "_cyinstall");
        const auto marker = root / "_cyinstall" / "portable.json";
        { std::ofstream out(marker); out << R"({"portable_format":1,"app_id":"mrmybal.cybinarylab"})"; }
        auto paths = cybinarylab::app::portable_storage(root / "bin" / "");
        require(paths && paths->config == root / "UserData" / "config" && paths->data == root / "UserData" / "data");
        fs::create_directories(paths->data / "cases");
        { std::ofstream note(paths->data / "cases" / "sample.txt"); note << "keep"; }
        fs::rename(root, work / "copy-B");
        root = work / "copy-B";
        paths = cybinarylab::app::portable_storage(root / "bin");
        require(paths && fs::is_regular_file(paths->data / "cases" / "sample.txt"));
        fs::create_directories(work / "outside");
        std::error_code symlink_error;
        fs::create_directory_symlink(work / "outside", root / "UserData" / "config", symlink_error);
        if (!symlink_error) {
            bool escaped = false;
            try { (void)cybinarylab::app::portable_storage(root / "bin"); }
            catch (const std::runtime_error&) { escaped = true; }
            require(escaped);
            fs::remove(root / "UserData" / "config");
            fs::create_directory_symlink(root / "UserData" / "data", root / "UserData" / "config");
            require(cybinarylab::app::portable_storage(root / "bin").has_value());
            fs::remove(root / "UserData" / "config");
        }
        { std::ofstream out(root / "_cyinstall" / "portable.json"); out << R"({"portable_format":1,"app_id":"other.application"})"; }
        bool rejected = false;
        try { (void)cybinarylab::app::portable_storage(root / "bin"); }
        catch (const std::runtime_error&) { rejected = true; }
        require(rejected);
        fs::remove_all(work);
        std::cout << "Installed mode, local portable data, relocation, path boundaries and invalid markers checked.\n";
        return 0;
    } catch (const std::exception& error) {
        fs::remove_all(work);
        std::cerr << error.what() << '\n';
        return 1;
    }
}
