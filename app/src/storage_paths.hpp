#pragma once

#include <cymcp/core.hpp>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>

namespace cybinarylab::app {

struct PortableStorage {
    std::filesystem::path config;
    std::filesystem::path data;
};

inline std::optional<PortableStorage> portable_storage(const std::filesystem::path& executable_directory) {
    namespace fs = std::filesystem;
    auto bin = executable_directory.lexically_normal();
    if (!bin.has_filename()) bin = bin.parent_path();
    if (bin.filename() != "bin") return std::nullopt;
    const auto root = bin.parent_path();
    const auto marker = root / "_cyinstall" / "portable.json";
    if (!fs::exists(marker)) return std::nullopt;
    const auto canonical_root = fs::weakly_canonical(root);
    const auto require_local = [&](const fs::path& path) {
        const auto relative = fs::weakly_canonical(path).lexically_relative(canonical_root);
        if (relative.empty() || relative.is_absolute() || *relative.begin() == "..") {
            throw std::runtime_error("CyBinaryLab portable paths must stay inside this copy.");
        }
    };
    require_local(bin);
    require_local(marker);
    for (const auto* directory : {"config", "data", "cache", "logs"}) {
        require_local(root / "UserData" / directory);
    }
    std::ifstream input(marker);
    const auto identity = cymcp::Json::parse(input, nullptr, false);
    if (!identity.is_object() || identity.value("portable_format", 0) != 1 ||
        identity.value("app_id", "") != "mrmybal.cybinarylab") {
        throw std::runtime_error("Invalid CyBinaryLab portable application marker.");
    }
    return PortableStorage{root / "UserData" / "config", root / "UserData" / "data"};
}

} // namespace cybinarylab::app
