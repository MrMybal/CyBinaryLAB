#pragma once

#include <cybinarylab/source.hpp>

#include <chrono>
#include <optional>
#include <string_view>

namespace cybinarylab {

struct PronomFormat {
    std::string puid;
    std::string name;
    std::string version;
    std::string mime_type;
    std::vector<std::string> extensions;
    bool has_binary_signature{};
    bool has_container_signature{};
};

struct PronomVersion {
    std::uint32_t binary{};
    std::uint32_t container{};
    std::string binary_sha256;
    std::string container_sha256;
};

struct DroidRuntime {
    std::filesystem::path java_executable; // Absolute path to a trusted JVM executable.
    std::filesystem::path command_line_jar; // DROID distribution, with its lib/ directory.
    std::filesystem::path scratch_root;    // Default is the system temporary directory.
};

struct PronomOptions {
    Offset max_input_bytes{512ull << 20};
    std::chrono::milliseconds backend_timeout{60'000};
    std::uint32_t heap_mib{512};
    std::string extension_hint; // Empty requests content-based identification.
};

struct PronomIdentification {
    PronomVersion catalog;
    std::vector<PronomFormat> matches;
    bool extension_used{};
};

class CYBINARYLAB_EXPORT PronomCatalog {
public:
    // Reads binary-signature.xml and container-signature.xml from the same directory.
    explicit PronomCatalog(const std::filesystem::path& directory);
    [[nodiscard]] PronomVersion version() const;
    [[nodiscard]] std::span<const PronomFormat> formats() const noexcept;
    [[nodiscard]] std::optional<PronomFormat> lookup(std::string_view puid) const;
    [[nodiscard]] std::vector<PronomFormat> by_extension(std::string_view extension) const;

    // Uses both official XML files with the configured DROID engine, locally.
    [[nodiscard]] PronomIdentification identify(
        const ByteSource& source, Range bytes, const DroidRuntime& runtime,
        const PronomOptions& options = {}, std::stop_token stop = {}) const;

private:
    struct State;
    std::shared_ptr<const State> state_;
};

} // namespace cybinarylab
