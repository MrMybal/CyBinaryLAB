#include "evidence_communication.hpp"

#include <iostream>

namespace {

using namespace cybinarylab;

template<class Char>
int run(int argc, Char** argv) {
    try {
        std::vector<app::McpEvidence> files;
        for (int i = 1; i < argc; ++i) {
            const std::filesystem::path option(argv[i]);
            if (option == "--help") {
                std::cout << "Usage: cybinarylab-mcp [--file PATH]...\n"
                    "Serves local evidence over CyToolsCore MCP stdio.\n"
                    "Use --version for the loaded native communication versions.\n";
                return 0;
            }
            if (option == "--version" && argc == 2) {
                std::cout << app::EvidenceCommunication::native_info().dump() << '\n';
                return 0;
            }
            if (option != "--file" || i == argc - 1) throw std::runtime_error("Expected --file PATH. See --help.");
            const std::filesystem::path path(argv[++i]);
            if (!std::filesystem::is_regular_file(path)) throw std::runtime_error("Evidence must be a regular file");
            files.push_back({"e" + std::to_string(files.size() + 1), cymcp::path_utf8(path.filename()), std::make_shared<FileSource>(path)});
        }
        app::EvidenceCommunication(std::move(files)).serve_mcp();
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
