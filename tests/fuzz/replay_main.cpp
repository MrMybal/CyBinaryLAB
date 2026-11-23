// Replay driver used when libFuzzer is unavailable (CYBINARYLAB_FUZZ_ENGINE=replay).
// Runs every file given on the command line, or found recursively in a given directory,
// through LLVMFuzzerTestOneInput once. Arguments starting with '-' are ignored so that
// libFuzzer-style command lines can be reused.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size);

namespace {

namespace fs = std::filesystem;

std::vector<std::uint8_t> read_file(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        std::fprintf(stderr, "error: cannot open %s\n", path.string().c_str());
        std::exit(2);
    }
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

void run_one(const std::string& name, const std::vector<std::uint8_t>& bytes) {
    // Exact-size heap copy so that AddressSanitizer catches reads past the input.
    std::unique_ptr<std::uint8_t[]> copy(new std::uint8_t[bytes.empty() ? 1 : bytes.size()]);
    std::copy(bytes.begin(), bytes.end(), copy.get());
    try {
        (void)LLVMFuzzerTestOneInput(copy.get(), bytes.size());
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FINDING: uncaught exception on %s: %s\n", name.c_str(), error.what());
        std::fflush(stderr);
        std::abort();
    } catch (...) {
        std::fprintf(stderr, "FINDING: uncaught non-standard exception on %s\n", name.c_str());
        std::fflush(stderr);
        std::abort();
    }
}

} // namespace

int main(int argc, char** argv) {
    std::vector<fs::path> inputs;
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument.empty() || argument.front() == '-') continue;
        const fs::path path(argument);
        std::error_code error;
        if (fs::is_directory(path, error)) {
            for (const auto& entry : fs::recursive_directory_iterator(path, error)) {
                if (entry.is_regular_file(error)) inputs.push_back(entry.path());
            }
        } else if (fs::is_regular_file(path, error)) {
            inputs.push_back(path);
        } else {
            std::fprintf(stderr, "error: %s is neither a file nor a directory\n", argument.c_str());
            return 2;
        }
    }
    std::sort(inputs.begin(), inputs.end());
    if (inputs.empty()) {
        std::fprintf(stderr, "usage: %s <file-or-directory>...\nerror: no input found\n", argv[0]);
        return 2;
    }
    run_one("<empty input>", {});
    for (const auto& path : inputs) {
        const auto name = path.string();
        std::fprintf(stderr, "Running: %s\n", name.c_str());
        run_one(name, read_file(path));
    }
    std::fprintf(stderr, "Replayed %zu input(s) without findings\n", inputs.size() + 1);
    return 0;
}
