#include "compile.h"
#include "judge.h"
#include "parseConfig.h"
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <print>
#include <span>

int main(int argc, char *argv[]) {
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
            auto compileResult = compile(config, source);
            if (!compileResult) {
                continue;
            }
            judge(config, compileResult->binary);
        }
    } catch (const std::exception &e) {
        std::println(std::cerr, "\033[1;31mError:\033[0m {}", e.what());

        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
