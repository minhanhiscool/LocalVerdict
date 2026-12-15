#include "src/compile.h"
#include "src/display.h"
#include "src/judge/judge.h"
#include "src/parseConfig.h"
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <print>
#include <span>
#include <system_error>
#if defined(_WIN32)
#include <windows.h>
#endif

namespace {
class ScopedFileRemover {
public:
    explicit ScopedFileRemover(const std::filesystem::path &path)
        : path_(path) {}

    ~ScopedFileRemover() {
        std::error_code ec;
        std::filesystem::remove(path_, ec);
    }
    ScopedFileRemover(const ScopedFileRemover &) = delete;
    ScopedFileRemover(ScopedFileRemover &&) = delete;
    ScopedFileRemover &operator=(const ScopedFileRemover &) = delete;
    ScopedFileRemover &operator=(ScopedFileRemover &&) = delete;

private:
    const std::filesystem::path &path_;
};
} // namespace

int main(int argc, char *argv[]) {
#if defined(_WIN32)
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    Config config;
    try {
        ScanCommandFlagsRes scanResult =
            scanCommandFlags(std::span(argv, argc));
        if (scanResult.exit) {
            return EXIT_SUCCESS;
        }

        if (scanResult.configFile) {
            config.configFile = *scanResult.configFile;
        }

        parseConfigFile(config, config.configFile);
        parseCommandFlags(config, std::span(argv, argc));

        for (const auto &source : config.sources) {
            compilerResult compileResult = compile(config, source);
            if (!compileResult) {
                continue;
            }

            ScopedFileRemover cleanup(compileResult->binary);
            JudgeResult judgeResult = judge(config, compileResult->binary);
            display(judgeResult, config);
        }
    } catch (const std::exception &e) {
        std::println(std::cerr, "\033[1;31mError:\033[0m {}", e.what());

        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
