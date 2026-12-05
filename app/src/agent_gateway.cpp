#include "agent_gateway.hpp"

#include <cymcp/insight.hpp>
#ifdef CYBINARYLAB_HAS_CODE_MODE
#include <cymcp/code_mode.hpp>
#endif

#include <cstdlib>
#include <algorithm>
#include <fstream>
#include <map>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace cybinarylab::app {
namespace {
using cymcp::Error;
using cymcp::Json;
constexpr std::size_t document_limit = 4 * 1024 * 1024;
#ifdef CYBINARYLAB_HAS_CODE_MODE
constexpr bool default_code_mode = true;
#else
constexpr bool default_code_mode = false;
#endif

std::filesystem::path executable_directory() {
#ifdef _WIN32
    std::vector<wchar_t> text(1024);
    while (text.size() <= 32768) {
        const auto length = GetModuleFileNameW(nullptr, text.data(), static_cast<DWORD>(text.size()));
        if (!length) break;
        if (length < text.size() - 1) return std::filesystem::path(std::wstring(text.data(), length)).parent_path();
        text.resize(text.size() * 2);
    }
#else
    std::vector<char> text(1024);
    while (text.size() <= 65536) {
        const auto length = readlink("/proc/self/exe", text.data(), text.size());
        if (length < 0) break;
        if (static_cast<std::size_t>(length) < text.size()) return std::filesystem::path(std::string(text.data(), length)).parent_path();
        text.resize(text.size() * 2);
    }
#endif
    throw Error("ConfigurationError", "Cannot locate the application documentation directory");
}

std::string file_uri(const std::filesystem::path& file) {
    const auto text = std::filesystem::absolute(file).generic_u8string();
    std::string uri = text.starts_with(u8"/") ? "file://" : "file:///";
    constexpr char hex[] = "0123456789ABCDEF";
    for (const auto value : text) {
        const auto byte = static_cast<unsigned char>(value);
        if ((byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') ||
            (byte >= '0' && byte <= '9') || byte == '/' || byte == ':' || byte == '-' || byte == '_' || byte == '.' || byte == '~') uri += static_cast<char>(byte);
        else { uri += '%'; uri += hex[byte >> 4]; uri += hex[byte & 15]; }
    }
    return uri;
}

Json application_defaults(const std::filesystem::path& directory) {
    Json result{{"codeMode", default_code_mode}, {"documentation", Json::array({
        {{"id", "ai-guide"}, {"title", "CyBinaryLab agent guide"}, {"kind", "ai"},
         {"uri", "cybinarylab://documentation/ai"}, {"format", "markdown"}, {"mimeType", "text/markdown"}, {"language", "en"}},
        {{"id", "manual"}, {"title", "CyBinaryLab full manual"}, {"kind", "app"},
         {"uri", file_uri(directory / "Documentation/Documentation.html") + "#/en/overview"},
         {"format", "cydoc"}, {"mimeType", "text/html"}, {"language", "en"}},
        {{"id", "manual-text"}, {"title", "CyDoc pages and searchable text (English and French)"}, {"kind", "app"},
         {"uri", "cybinarylab://documentation/pages"}, {"format", "cydoc-manifest"}, {"mimeType", "application/json"}}
    })}, {"resources", Json::object()}};
    for (auto& link : result["documentation"]) link["version"] = CYBINARYLAB_APP_VERSION;
    for (const auto& [uri, path] : std::initializer_list<std::pair<const char*, const char*>>{
            {"cybinarylab://documentation/ai", "agent/AgentGuide.md"},
            {"cybinarylab://documentation/pages", "Documentation/DocData/manifest.json"}}) {
        if (std::filesystem::is_regular_file(directory / path)) result["resources"][uri] = path;
    }
    return result;
}

AgentOptions application_options() {
    const auto directory = executable_directory();
    return agent_options(application_defaults(directory), directory);
}

std::string read_file(const std::filesystem::path& path, std::size_t expected) {
    std::ifstream input(path, std::ios::binary);
    std::string result(expected, '\0');
    if (!input || !input.read(result.data(), static_cast<std::streamsize>(expected)) || input.peek() != EOF)
        throw Error("DocumentUnavailable", "Configured document is unavailable or has changed size");
    return result;
}

struct Document {
    std::filesystem::path path;
    std::size_t size;
    std::mutex mutex;
    std::shared_ptr<const std::string> snapshot;

    std::string read(std::size_t offset, std::size_t length, const cymcp::CallContext& context) {
        CYMCP_INSIGHT_SCOPE("CyBinaryLab/DocumentRead");
        context.cancellation.check();
        std::lock_guard lock(mutex);
        if (!snapshot) snapshot = std::make_shared<const std::string>(read_file(path, size));
        context.cancellation.check();
        return snapshot->substr(std::min(offset, size), std::min(length, size - std::min(offset, size)));
    }
};
}

AgentOptions agent_options(const std::filesystem::path& config) {
    auto path = config;
    if (path.empty()) {
#ifdef _WIN32
        const auto* environment = _wgetenv(L"CYBINARYLAB_GATEWAY_CONFIG");
        if (!environment || !*environment) return application_options();
        path = environment;
#else
        const auto* environment = std::getenv("CYBINARYLAB_GATEWAY_CONFIG");
        if (!environment || !*environment) return application_options();
        path = std::filesystem::u8path(environment);
#endif
    }
    const auto size = std::filesystem::file_size(path);
    if (size > document_limit) throw Error("ConfigurationError", "Gateway configuration exceeds 4 MiB");
    return agent_options(Json::parse(read_file(path, static_cast<std::size_t>(size))),
        std::filesystem::absolute(path).parent_path());
}

AgentOptions agent_options(const Json& config, const std::filesystem::path& base) {
    CYMCP_INSIGHT_SCOPE("CyBinaryLab/GatewayConfiguration");
    if (!config.is_object()) throw Error("ConfigurationError", "Gateway configuration must be an object");
    for (const auto& [key, value] : config.items()) {
        if (key != "mode" && key != "codeMode" && key != "documentation" && key != "resources")
            throw Error("ConfigurationError", "Unknown gateway configuration field");
    }
    AgentOptions options;
    const auto mode = config.value("mode", std::string("deferred"));
    if (mode != "deferred" && mode != "direct") throw Error("ConfigurationError", "Expected deferred or direct mode");
    options.direct_mcp = mode == "direct";
    options.code_mode = config.value("codeMode", !options.direct_mcp && default_code_mode);
#ifndef CYBINARYLAB_HAS_CODE_MODE
    if (options.code_mode) throw Error("Unsupported", "Build CyBinaryLab with CYBINARYLAB_WITH_CODE_MODE=ON and CyMCPSDK with CYMCP_BUILD_CODE_MODE=ON");
#endif
    if (options.direct_mcp && options.code_mode) throw Error("ConfigurationError", "Code Mode requires deferred MCP");
    const auto links = config.value("documentation", Json::array());
    if (!links.is_array() || links.size() > 1024) throw Error("ConfigurationError", "Expected at most 1024 documentation links");
    for (const auto& entry : links) {
        cymcp::DocumentationLink link;
        link.id = entry.at("id");
        link.title = entry.at("title");
        link.uri = entry.at("uri");
        link.kind = entry.value("kind", link.kind);
        link.format = entry.value("format", link.format);
        link.mime_type = entry.value("mimeType", std::string{});
        link.description = entry.value("description", std::string{});
        link.language = entry.value("language", std::string{});
        link.version = entry.value("version", std::string{});
        options.gateway.documentation.push_back(std::move(link));
    }
    const auto files = config.value("resources", Json::object());
    if (!files.is_object()) throw Error("ConfigurationError", "Documentation resources must map registered URIs to host files");
    Json sizes = Json::object();
    for (const auto& [uri, location] : files.items()) {
        const auto link = std::ranges::find(options.gateway.documentation, uri, &cymcp::DocumentationLink::uri);
        if (link == options.gateway.documentation.end()) throw Error("ConfigurationError", "Resource requires an indexed documentation link");
        auto document = std::make_shared<Document>();
        document->path = base / std::filesystem::u8path(location.get<std::string>());
        if (!std::filesystem::is_regular_file(document->path)) throw Error("ConfigurationError", "Documentation resource must be a regular file");
        const auto size = std::filesystem::file_size(document->path);
        if (size > document_limit) throw Error("ConfigurationError", "Documentation resource exceeds 4 MiB");
        document->size = static_cast<std::size_t>(size);
        cymcp::Resource resource;
        resource.uri = uri;
        resource.name = link->title;
        resource.mime_type = link->mime_type.empty() ? "text/plain" : link->mime_type;
        resource.size = document->size;
        resource.read = [document](std::size_t offset, std::size_t length, const cymcp::CallContext& context) {
            return document->read(offset, length, context);
        };
        options.documents.push_back(std::move(resource));
        sizes[uri] = document->size;
    }
    // Validate all SDK metadata without invoking a resource callback or changing live state.
    (void)agent_gateway(std::make_shared<cymcp::Registry>(), options);
    options.native_config = {{"mode", mode}, {"codeMode", options.code_mode}, {"documentation", links}, {"resourceSizes", sizes}};
    return options;
}

std::string agent_operation_name(const std::string& name) {
    static const std::map<std::string, std::string> names{
        {"list_evidence", "evidence.list"}, {"read_bytes", "evidence.read_bytes"},
        {"sha256_range", "evidence.sha256_range"}, {"search_hex", "analysis.search_hex"},
        {"scan_signatures", "analysis.scan_signatures"}, {"triage", "analysis.triage"},
        {"compare", "analysis.compare"}, {"inspect_executable", "executable.inspect"},
        {"disassemble_section", "executable.disassemble_section"}, {"ai_communication_status", "runtime.communication_status"}};
    const auto found = names.find(name);
    return found == names.end() ? "operations." + name : found->second;
}

AgentGateway agent_gateway(std::shared_ptr<const cymcp::Registry> operations, const AgentOptions& options) {
    CYMCP_INSIGHT_SCOPE("CyBinaryLab/Gateway");
    auto resources = std::make_shared<cymcp::ResourceRegistry>(cymcp::Policy::allow_all(), options.gateway.resources);
    for (const auto& document : options.documents) resources->add(document);
#ifdef CYBINARYLAB_HAS_CODE_MODE
    if (options.code_mode) {
        cymcp::CodeModeOptions code;
        code.gateway = options.gateway;
        cymcp::CodeModeGateway gateway(std::move(operations), code, resources);
        return {gateway.tools(), resources};
    }
#endif
    cymcp::ToolGateway gateway(std::move(operations), options.gateway, resources);
    return {gateway.tools(), resources};
}
} // namespace cybinarylab::app
