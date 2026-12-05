#include "evidence_communication.hpp"
#include "application_trace.hpp"

#include <iostream>

namespace {

using namespace cybinarylab;

template<class Char>
int run(int argc, Char** argv) {
    app::ApplicationTrace trace;
    CYMCP_INSIGHT_SCOPE("CyBinaryLab/McpRun");
    try {
        std::vector<app::McpEvidence> files;
        std::filesystem::path configuration;
        bool code_mode = false, no_code_mode = false, direct = false;
        for (int i = 1; i < argc; ++i) {
            const std::filesystem::path option(argv[i]);
            if (option == "--help") {
                std::cout << "Usage: cybinarylab-mcp [--file PATH]... [--config FILE] [--code-mode | --no-code-mode | --direct-tools]\n"
                    "Serves local evidence over CyToolsCore MCP stdio.\n"
                    "Use --version for the loaded native communication versions.\n";
                return 0;
            }
            if (option == "--version" && argc == 2) {
                std::cout << app::EvidenceCommunication::native_info().dump() << '\n';
                return 0;
            }
            if (option == "--config" && i + 1 < argc) { configuration = argv[++i]; continue; }
            if (option == "--code-mode") { code_mode = true; continue; }
            if (option == "--no-code-mode") { no_code_mode = true; continue; }
            if (option == "--direct-tools") { direct = true; continue; }
            if (option != "--file" || i == argc - 1) throw std::runtime_error("Expected --file PATH. See --help.");
            const std::filesystem::path path(argv[++i]);
            if (!std::filesystem::is_regular_file(path)) throw std::runtime_error("Evidence must be a regular file");
            files.push_back({"e" + std::to_string(files.size() + 1), cymcp::path_utf8(path.filename()), std::make_shared<FileSource>(path)});
        }
        auto options = app::agent_options(configuration);
        if (code_mode && (no_code_mode || direct)) throw cymcp::Error("ConfigurationError", "Choose one execution mode");
        options.code_mode = no_code_mode || direct ? false : options.code_mode || code_mode;
        options.direct_mcp = options.direct_mcp || direct;
#ifndef CYBINARYLAB_HAS_CODE_MODE
        if (options.code_mode) throw cymcp::Error("Unsupported", "Rebuild CyBinaryLab and CyMCPSDK with Code Mode enabled");
#endif
        if (options.code_mode && options.direct_mcp) throw cymcp::Error("ConfigurationError", "Code Mode requires deferred MCP");
        options.native_config["codeMode"] = options.code_mode;
        options.native_config["mode"] = options.direct_mcp ? "direct" : "deferred";
        app::EvidenceCommunication(std::move(files), std::move(options)).serve_mcp();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}

} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) { return run(argc, argv); }
#else
int main(int argc, char** argv) { return run(argc, argv); }
#endif
