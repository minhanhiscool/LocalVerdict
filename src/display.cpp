#include "display.h"
#include "src/judge/judge.h"
#include "src/parseConfig.h"
#include <array>
#include <cmath>
#include <filesystem>
#include <format>
#include <iterator>
#include <print>
#include <string>
#include <string_view>
#include <variant>
#if defined(__linux__) || defined(__APPLE__)
#include <sys/ioctl.h>
#include <unistd.h>
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
int getTerminalWidth() {
#if defined(_WIN32)
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &csbi)) {
        return csbi.srWindow.Right - csbi.srWindow.Left + 1;
    }
#elif defined(__linux__) || defined(__APPLE__)
    winsize wins{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &wins) == 0 && wins.ws_col > 0) {
        return wins.ws_col;
    }
#endif
    return 80;
}

std::string urlEncodePath(std::string_view path) {
    constexpr std::array<char, 16> hex = {'0', '1', '2', '3', '4', '5',
                                          '6', '7', '8', '9', 'A', 'B',
                                          'C', 'D', 'E', 'F'};

    std::string result;
    result.reserve(path.size());

    for (unsigned char c : path) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
            c == '~' || c == '/' || c == ':') {
            result += static_cast<char>(c);
        } else {
            result += '%';
            result += hex.at(c >> 4);
            result += hex.at(c & 0x0F);
        }
    }

    return result;
}

std::string makeHyperlink(const std::filesystem::path &path,
                          std::string_view text) {
    const auto resolved = path.empty() ? std::filesystem::current_path()
                                       : std::filesystem::absolute(path);
    const auto absolute = resolved.generic_string();

#if defined(_WIN32)
    std::string uri;
    if (absolute.starts_with("//")) {
        uri = "file:" + urlEncodePath(absolute);
    } else {
        uri = "file:///" + urlEncodePath(absolute);
    }
#else
    const auto uri = "file://" + urlEncodePath(absolute);
#endif

    return std::format("\033]8;;{}\033\\{}\033]8;;\033\\", uri, text);
}

constexpr std::string_view getTextFromVerdict(Verdict verdict) {
    switch (verdict) {
    case Verdict::AC:
        return "\033[32mAccepted\033[39m";
    case Verdict::MLE:
        return "\033[33mMemory Limit Error\033[39m";
    case Verdict::OLE:
        return "\033[33mOutput Limit Error\033[39m";
    case Verdict::RTE:
        return "\033[33mRuntime Error\033[39m";
    case Verdict::TLE:
        return "\033[33mTime Limit Error\033[39m";
    case Verdict::WA:
        return "\033[31mWrong Answer\033[39m";
    default:
        return "\033[90mNone\033[39m";
    }
}

void displayTestcaseInfo(const std::vector<Results> &results) {
    struct maxColumnWidth {
        std::size_t testcaseSize{0};
        std::size_t verdictSize{0};
        std::size_t exitSize{0};
        std::size_t timeSize{0};
    } sizeofInfo;

    int counter = 0;
    for (const auto &testcase : results) {
        counter++;
        sizeofInfo.testcaseSize =
            std::max(sizeofInfo.testcaseSize,
                     std::format("Testcase {}: {}", counter,
                                 testcase.id.stem().generic_string())
                         .size());
        sizeofInfo.verdictSize =
            std::max(sizeofInfo.verdictSize,
                     getTextFromVerdict(testcase.verdict).size());
        sizeofInfo.exitSize = std::max(
            sizeofInfo.exitSize, std::to_string(testcase.exitStatus).size());
        sizeofInfo.timeSize = std::max(
            sizeofInfo.timeSize, std::format("{}", testcase.timeSpent).size());
    }

    counter = 0;
    for (const auto &testcase : results) {
        counter++;
        const std::string filename = testcase.id.stem().generic_string();
        const std::size_t offset = std::format("Testcase {}: ", counter).size();

        auto testcasePrefix = std::format(
            "Testcase {}: {}{}", counter,
            makeHyperlink(testcase.id.parent_path(), filename),
            std::string(sizeofInfo.testcaseSize - offset - filename.size(),
                        ' '));

        std::println("{}  |  Verdict: {:<{}}  |  "
                     "Exit Code: {:<{}}  |  Time Taken: {:<{}}  |  "
                     "Peak Memory: {:.2f}KiB",

                     testcasePrefix, getTextFromVerdict(testcase.verdict),
                     sizeofInfo.verdictSize, testcase.exitStatus,
                     sizeofInfo.exitSize, testcase.timeSpent,
                     sizeofInfo.timeSize,
                     static_cast<double>(testcase.peakMemory) / 1024.0);
    }
}
} // namespace

void display(const JudgeResult &judgeResult, const Config &config) {
    const int terminalWidth = getTerminalWidth();
    std::println(
        "Verdict: \033[1m{}\033[0m  |  Score: \033[1m{:.2f}\033[0m  |  "
        "Time Taken: \033[1m{}\033[0m  |  Peak Memory: \033[1m{:.2f}KiB\033[0m",

        getTextFromVerdict(judgeResult.verdict), judgeResult.score,
        judgeResult.timeSpent,
        static_cast<double>(judgeResult.peakMemory) / 1024.0);

    std::println("{}", std::string(terminalWidth, '-'));

    if (std::holds_alternative<TestcasePaths>(config.testcases)) {
        if (judgeResult.subresults.empty() ||
            judgeResult.subresults[0].subresults.empty()) {
            return;
        }
        const Results &testcase = judgeResult.subresults[0].subresults[0];
        std::println(
            "Testcase: {}  |  Verdict: {}  |  Exit Code: {}  |  Time Taken: {} "
            " |  Peak Memory: {:.2f}KiB",

            makeHyperlink(testcase.id.parent_path(),
                          testcase.id.stem().generic_string()),
            getTextFromVerdict(testcase.verdict), testcase.exitStatus,
            testcase.timeSpent,
            static_cast<double>(testcase.peakMemory) / 1024.0);
        return;
    }

    if (config.subtasks.empty()) {
        if (!judgeResult.subresults.empty()) {
            displayTestcaseInfo(judgeResult.subresults[0].subresults);
        }
    } else {
        int counter = 0;
        for (const auto &subtask : judgeResult.subresults) {
            counter++;
            std::println(
                "Subtask {}: Verdict: \033[1m{}\033[0m  |  Score: "
                "\033[1m{:.2f}\033[0m  |  Time Taken: \033[1m{}\033[0m  |  "
                "Peak Memory: \033[1m{:.2f}KiB\033[0m",

                counter, getTextFromVerdict(subtask.verdict), subtask.score,
                subtask.timeSpent,
                static_cast<double>(subtask.peakMemory) / 1024.0);

            std::println("{}", std::string(terminalWidth / 2, '-'));
            displayTestcaseInfo(subtask.subresults);
            std::println("{}", std::string(terminalWidth / 2, '-'));
        }
    }
}
