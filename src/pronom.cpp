#include <cybinarylab/pronom.hpp>

#include "detail.hpp"
#include "process.hpp"

#include <pugixml.hpp>

#include <charconv>
#include <fstream>
#include <random>
#include <ranges>
#include <unordered_set>

#ifndef _WIN32
#include <cerrno>
#include <sys/stat.h>
#endif

namespace cybinarylab {
namespace {

using namespace detail;
namespace fs = std::filesystem;

constexpr Offset max_catalog_bytes = 64ull << 20;
constexpr Offset max_droid_output = 1ull << 20;

bool puid_valid(std::string_view puid) {
    if (puid.starts_with("x-fmt/")) puid.remove_prefix(6);
    else if (puid.starts_with("fmt/")) puid.remove_prefix(4);
    else return false;
    return !puid.empty() && std::ranges::all_of(puid, [](char c) { return c >= '0' && c <= '9'; });
}

std::string normalized_extension(std::string_view extension) {
    if (extension.starts_with('.')) extension.remove_prefix(1);
    std::string result(extension);
    for (auto& c : result) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return result;
}

std::uint32_t version_number(std::string_view text) {
    std::uint32_t version = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), version);
    require(result.ec == std::errc{} && result.ptr == text.data() + text.size() && version > 0,
        ErrorCode::invalid_format, "Invalid PRONOM signature version");
    return version;
}

Bytes load_xml(const fs::path& path, pugi::xml_document& document) {
    const FileSource source(path);
    auto data = read_bytes(source, source.extent(), max_catalog_bytes);
    require(!data.empty() && document.load_buffer(data.data(), data.size()),
        ErrorCode::invalid_format, "Cannot read PRONOM signature XML");
    return data;
}

std::string digest(const Bytes& bytes) {
    const MemorySource source(bytes);
    return sha256(source, source.extent());
}

class ScratchDirectory {
public:
    explicit ScratchDirectory(const fs::path& requested_root) {
        std::error_code error;
        const auto root = requested_root.empty() ? fs::temp_directory_path(error) : fs::absolute(requested_root, error);
        require(!error && fs::is_directory(root, error), ErrorCode::io, "Invalid PRONOM scratch directory");
        std::random_device random;
        for (int attempt = 0; attempt < 16; ++attempt) {
            const auto candidate = root / ("cybinarylab-pronom-" + std::to_string(random())
                + "-" + std::to_string(random()));
#ifdef _WIN32
            if (fs::create_directory(candidate, error)) {
#else
            if (::mkdir(candidate.c_str(), S_IRWXU) == 0) {
#endif
                path_ = candidate;
                return;
            }
#ifndef _WIN32
            error = std::error_code(errno, std::generic_category());
#endif
            require(!error || error == std::errc::file_exists, ErrorCode::io, "Cannot create PRONOM workspace");
        }
        throw Error(ErrorCode::io, "Cannot allocate a private PRONOM workspace");
    }
    ~ScratchDirectory() {
        std::error_code ignored;
        fs::remove_all(path_, ignored);
    }
    ScratchDirectory(const ScratchDirectory&) = delete;
    ScratchDirectory& operator=(const ScratchDirectory&) = delete;
    [[nodiscard]] const fs::path& path() const noexcept { return path_; }

private:
    fs::path path_;
};

void stage(const fs::path& path, const ByteSource& source, Range bytes, std::stop_token stop) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    require(static_cast<bool>(output), ErrorCode::io, "Cannot open file in PRONOM workspace");
    copy_bytes(source, bytes, output, stop);
    output.close();
    require(static_cast<bool>(output), ErrorCode::io, "Cannot finish writing PRONOM input");
}

fs::path java_property(const char* key, const fs::path& value) {
    fs::path result(key);
    result += value;
    return result;
}

std::vector<std::string> csv_row(std::string_view row) {
    std::vector<std::string> result;
    std::size_t position = 0;
    for (;;) {
        std::string field;
        if (position < row.size() && row[position] == '"') {
            ++position;
            bool closed = false;
            while (position < row.size()) {
                const auto c = row[position++];
                if (c != '"') {
                    field.push_back(c);
                } else if (position < row.size() && row[position] == '"') {
                    field.push_back('"');
                    ++position;
                } else {
                    closed = true;
                    break;
                }
            }
            require(closed, ErrorCode::backend_failed, "Invalid DROID CSV field");
        } else {
            const auto end = row.find(',', position);
            field = std::string(row.substr(position, end - position));
            position = end == std::string_view::npos ? row.size() : end;
        }
        result.push_back(std::move(field));
        if (position == row.size()) return result;
        require(row[position] == ',', ErrorCode::backend_failed, "Invalid DROID CSV separator");
        ++position;
    }
}

std::vector<std::string> read_puids(const ByteSource& source) {
    const auto data = read_bytes(source, source.extent(), max_droid_output);
    require(!data.empty(), ErrorCode::backend_failed, "DROID did not return identification data");
    std::string_view text(reinterpret_cast<const char*>(data.data()), data.size());
    if (text.starts_with("\xef\xbb\xbf")) text.remove_prefix(3);
    std::vector<std::string> puids;
    bool header = false;
    bool had_record = false;
    while (!text.empty()) {
        const auto eol = text.find('\n');
        auto line = text.substr(0, eol);
        text = eol == std::string_view::npos ? std::string_view{} : text.substr(eol + 1);
        if (line.ends_with('\r')) line.remove_suffix(1);
        if (line.empty()) continue;
        const auto fields = csv_row(line);
        if (!header) {
            require(fields.size() == 2 && fields[0] == "FILE_PATH" && fields[1] == "PUID",
                ErrorCode::backend_failed, "DROID CSV header missing");
            header = true;
            continue;
        }
        had_record = true;
        for (std::size_t i = 1; i < fields.size(); ++i) {
            if (fields[i].empty()) continue;
            require(puid_valid(fields[i]), ErrorCode::backend_failed, "DROID returned an invalid PUID");
            if (std::ranges::find(puids, fields[i]) == puids.end()) puids.push_back(fields[i]);
        }
    }
    require(header && had_record, ErrorCode::backend_failed, "DROID identification record missing");
    return puids;
}

} // namespace

struct PronomCatalog::State {
    PronomVersion version;
    Bytes binary;
    Bytes container;
    std::vector<PronomFormat> formats;
};

PronomCatalog::PronomCatalog(const fs::path& directory) {
    pugi::xml_document binary;
    pugi::xml_document container;
    auto state = std::make_shared<State>();
    state->binary = load_xml(directory / "binary-signature.xml", binary);
    state->container = load_xml(directory / "container-signature.xml", container);
    const auto binary_root = binary.child("FFSignatureFile");
    const auto container_root = container.child("ContainerSignatureMapping");
    const auto formats = binary_root.child("FileFormatCollection");
    const auto mappings = container_root.child("FileFormatMappings");
    require(binary_root && container_root && formats && mappings,
        ErrorCode::invalid_format, "Incomplete PRONOM signature catalogs");
    state->version = {version_number(binary_root.attribute("Version").value()),
        version_number(container_root.attribute("signatureVersion").value()),
        digest(state->binary), digest(state->container)};
    std::unordered_set<std::string> container_puids;
    for (const auto mapping : mappings.children("FileFormatMapping")) {
        container_puids.emplace(mapping.attribute("Puid").value());
    }
    std::unordered_set<std::string> loaded_puids;
    for (const auto entry : formats.children("FileFormat")) {
        PronomFormat format{entry.attribute("PUID").value(), entry.attribute("Name").value(),
            entry.attribute("Version").value(), entry.attribute("MIMEType").value(), {},
            static_cast<bool>(entry.child("InternalSignatureID")), false};
        require(puid_valid(format.puid) && !format.name.empty() && loaded_puids.insert(format.puid).second,
            ErrorCode::invalid_format, "Invalid or duplicated PRONOM format");
        for (const auto ext : entry.children("Extension")) {
            auto value = normalized_extension(ext.child_value());
            if (!value.empty()) format.extensions.push_back(std::move(value));
        }
        format.has_container_signature = container_puids.contains(format.puid);
        state->formats.push_back(std::move(format));
    }
    require(!state->formats.empty(), ErrorCode::invalid_format, "PRONOM format catalog is empty");
    state_ = std::move(state);
}

PronomVersion PronomCatalog::version() const { return state_->version; }
std::span<const PronomFormat> PronomCatalog::formats() const noexcept { return state_->formats; }

std::optional<PronomFormat> PronomCatalog::lookup(std::string_view puid) const {
    const auto found = std::ranges::find(state_->formats, puid, &PronomFormat::puid);
    if (found == state_->formats.end()) return std::nullopt;
    return *found;
}

std::vector<PronomFormat> PronomCatalog::by_extension(std::string_view extension) const {
    const auto ext = normalized_extension(extension);
    std::vector<PronomFormat> result;
    for (const auto& format : state_->formats) {
        if (std::ranges::find(format.extensions, ext) != format.extensions.end()) result.push_back(format);
    }
    return result;
}

PronomIdentification PronomCatalog::identify(const ByteSource& source, Range bytes,
    const DroidRuntime& runtime, const PronomOptions& options, std::stop_token stop) const {
    check_range(source, bytes);
    check_stop(stop);
    require(bytes.length <= options.max_input_bytes, ErrorCode::limit_exceeded, "PRONOM input limit exceeded");
    const auto ext = normalized_extension(options.extension_hint);
    require(ext.size() <= 32 && std::ranges::all_of(ext, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
    }), ErrorCode::invalid_argument, "Invalid PRONOM extension hint");
    require(options.backend_timeout.count() > 0 && options.heap_mib >= 128 && options.heap_mib <= 8192,
        ErrorCode::invalid_argument, "Invalid DROID runtime limits");
    std::error_code error;
    require(runtime.java_executable.is_absolute() && fs::is_regular_file(runtime.java_executable, error)
        && runtime.command_line_jar.is_absolute() && fs::is_regular_file(runtime.command_line_jar, error),
        ErrorCode::invalid_argument, "Provide absolute paths to Java and to the DROID command-line JAR");

    const ScratchDirectory scratch(runtime.scratch_root);
    const auto path = scratch.path();
    const auto evidence = path / (ext.empty() ? "evidence" : "evidence." + ext);
    const auto binary_path = path / "binary-signature.xml";
    const auto container_path = path / "container-signature.xml";
    const auto output = path / "output.csv";
    const auto errors = path / "errors.log";
    stage(evidence, source, bytes, stop);
    const MemorySource binary(state_->binary);
    const MemorySource container(state_->container);
    stage(binary_path, binary, binary.extent(), stop);
    stage(container_path, container, container.extent(), stop);
    const std::array<fs::path, 16> arguments{
        "-Djava.awt.headless=true", "-Dfile.encoding=UTF-8",
        java_property("-Djava.io.tmpdir=", path), java_property("-DdroidUserDir=", path),
        java_property("-DdroidTempDir=", path), java_property("-DdroidLogDir=", path),
        "-Xmx" + std::to_string(options.heap_mib) + "m", "-jar", runtime.command_line_jar,
        "-q", "-Nr", evidence, "-Ns", binary_path, "-Nc", container_path};

    const auto status = run_process(runtime.java_executable, arguments, output, errors,
        options.backend_timeout, max_droid_output, stop);
    require(status == 0, ErrorCode::backend_failed, "DROID exited with an error");
    const FileSource csv(output);
    PronomIdentification result{version(), {}, !ext.empty()};
    for (const auto& puid : read_puids(csv)) {
        auto format = lookup(puid);
        require(format.has_value(), ErrorCode::backend_failed, "DROID PUID is absent from the loaded catalog");
        result.matches.push_back(std::move(*format));
    }
    return result;
}

} // namespace cybinarylab
