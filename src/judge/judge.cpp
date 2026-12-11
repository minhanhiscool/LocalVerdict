#include "judge.h"
#include "parseConfig.h"
#include "reproc++/drain.hpp"
#include "reproc++/reproc.hpp"
#include "spinnercpp.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <flat_map>
#include <format>
#include <fstream>
#include <limits>
#include <ranges>
#include <stdexcept>
#include <thread>
#include <variant>

#if defined(__linux__)
#include <charconv>
#elif defined(__APPLE__)
#include <libproc.h>
#include <sys/resource.h>
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// buffer for clang-format stupid header reordering
#include <psapi.h>
#endif

namespace {

class LimitedOutputSink {
public:
    LimitedOutputSink(std::string &output, std::size_t limit)
        : output_(output), limit_(limit) {}

    std::error_code operator()(reproc::stream stream,
                               const std::uint8_t *buffer, std::size_t size) {
        if (stream != reproc::stream::out || size == 0) {
            return {};
        }

        const std::size_t remaining =
            output_.size() < limit_ ? limit_ - output_.size() : 0;

        const std::size_t toAppend = std::min(size, remaining);

        const auto oldSize = output_.size();
        output_.resize(oldSize + toAppend);

        if (toAppend > 0) {
            std::memcpy(output_.data() + oldSize, buffer, toAppend);
        }

        if (size > remaining) {
            exceeded_ = true;
            return std::make_error_code(std::errc::no_buffer_space);
        }

        return {};
    }

    [[nodiscard]] bool exceeded() const noexcept { return exceeded_; }

private:
    std::string &output_;
    std::size_t limit_;
    bool exceeded_{false};
};

struct DirTestcasePaths {
    std::filesystem::path id;
    std::filesystem::path input;
    std::filesystem::path output;
};

std::size_t readPeakMemory(int pid) {
    if (pid <= 0) {
        return 0;
    }
#if defined(__linux__)
    std::ifstream file("/proc/" + std::to_string(pid) + "/status");
    std::string line;
    while (std::getline(file, line)) {
        if (line.starts_with("VmHWM:")) {
            auto pos = line.find_first_of("0123456789");
            if (pos != std::string::npos) {
                std::size_t kb = 0;
                const char *first = line.data() + pos;
                const char *last = line.data() + line.size();
                auto [ptr, ec] = std::from_chars(first, last, kb);
                if (ec == std::errc()) {
                    return kb * 1024;
                }
            }
            return 0;
        }
    }
    return 0;
#elif defined(__APPLE__)
    rusage_info_v4 rusage{};
    if (proc_pid_rusage(pid, RUSAGE_INFO_V4,
                        reinterpret_cast<rusage_info_t *>(&rusage)) == 0) {
        return static_cast<std::size_t>(rusage.ri_lifetime_max_phys_footprint);
    }
    proc_taskinfo taskInfo{};
    if (proc_pidinfo(pid, PROC_PIDTASKINFO, 0, &taskInfo, sizeof(taskInfo)) ==
        sizeof(taskInfo)) {
        return static_cast<std::size_t>(taskInfo.pti_resident_size);
    }
    return 0;
#elif defined(_WIN32)
    HANDLE handle =
        OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE,
                    static_cast<DWORD>(pid));
    if (handle == nullptr) {
        handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
                             static_cast<DWORD>(pid));
    }
    if (handle == nullptr) {
        return 0;
    }
    PROCESS_MEMORY_COUNTERS pmc{};
    std::size_t peak = 0;
    if (GetProcessMemoryInfo(handle, &pmc, sizeof(pmc))) {
        peak = static_cast<std::size_t>(pmc.PeakWorkingSetSize);
    }
    CloseHandle(handle);
    return peak;
#else
    (void)pid;
    return 0;
#endif
}

Results execute(const Config &config, const std::filesystem::path &input,
                const std::filesystem::path &binary) {
    Results result;
    std::string output;

    std::string inputStr = input.string();
    reproc::options options;

    options.redirect.in.type = reproc::redirect::path_;
    options.redirect.in.path = inputStr.c_str();

    options.redirect.out.type = reproc::redirect::pipe;
    options.redirect.err.type = reproc::redirect::discard;

    auto deadlineMs = std::clamp<std::chrono::milliseconds::rep>(
        config.timeLimit.count(), 1, std::numeric_limits<int>::max());
    options.deadline = reproc::milliseconds(static_cast<int>(deadlineMs));

    options.stop.first = {.action = reproc::stop::wait,
                          .timeout = reproc::deadline};
    options.stop.second = {.action = reproc::stop::kill,
                           .timeout = std::chrono::milliseconds(50)};
    std::filesystem::path absBinary = std::filesystem::absolute(binary);
    std::vector<std::string> args{absBinary.string()};

    reproc::process process;
    auto startTime = std::chrono::steady_clock::now();

    if (auto ec = process.start(args, options); ec) {
        throw std::runtime_error("Failed to start process: " + ec.message());
    }

    auto [pid, pid_ec] = process.pid();

    std::size_t maxMem{0};
    bool isMle{false};
    bool isOle = false;
    bool isTle = false;

    {
        std::jthread monitor([&](const std::stop_token &stopToken) {
            if (pid_ec || pid <= 0) {
                return;
            }
            while (!stopToken.stop_requested()) {
                std::size_t mem = readPeakMemory(pid);
                maxMem = std::max(mem, maxMem);

                if (config.memoryLimit > 0 && mem > config.memoryLimit) {
                    isMle = true;
                    process.kill();
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        });

        LimitedOutputSink sink(output, config.outputLimit);
        std::error_code drainEc =
            reproc::drain(process, sink, reproc::sink::null);
        isOle = sink.exceeded();
        isTle = (drainEc == std::errc::timed_out);
    }

    if (isTle || isOle) {
        process.kill();
    }

    auto [status, stop_ec] = process.stop(options.stop);
    auto endTime = std::chrono::steady_clock::now();

    result.timeSpent = std::chrono::duration_cast<std::chrono::milliseconds>(
        endTime - startTime);
    result.peakMemory = maxMem;
    result.exitStatus = status;

    if (isMle ||
        (config.memoryLimit > 0 && result.peakMemory > config.memoryLimit)) {
        result.verdict = Verdict::MLE;
    } else if (isOle) {
        result.verdict = Verdict::OLE;
    } else if (isTle || result.timeSpent >= config.timeLimit) {
        result.verdict = Verdict::TLE;
    } else if (stop_ec || result.exitStatus != 0) {
        result.verdict = Verdict::RTE;
    }

    if (result.verdict == Verdict::None) {
        result.output = output;
    }
    return result;
}
std::string normalizeOutput(std::string_view s) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start < s.size()) {
        auto end = s.find('\n', start);
        std::string_view line = (end == std::string_view::npos)
                                    ? s.substr(start)
                                    : s.substr(start, end - start);

        while (!line.empty() && (line.back() == ' ' || line.back() == '\t' ||
                                 line.back() == '\r')) {
            line.remove_suffix(1);
        }
        lines.emplace_back(line);
        if (end == std::string_view::npos) {
            break;
        }
        start = end + 1;
    }

    while (!lines.empty() && lines.back().empty()) {
        lines.pop_back();
    }

    auto joined = lines | std::views::join_with('\n');

    std::string result(joined.begin(), joined.end());
    return result;
}

std::string readFileContent(const std::filesystem::path &p) {
    std::ifstream file(p);
    if (!file) {
        return "";
    }
    return {(std::istreambuf_iterator<char>(file)),
            std::istreambuf_iterator<char>()};
}

std::vector<DirTestcasePaths>
recursiveFindAllTestcases(const std::filesystem::path &root) {
    if (!std::filesystem::is_directory(root)) {
        throw std::runtime_error(std::format(
            "{} is not a valid testcase directory: No such directory",
            root.string()));
    }
    std::flat_map<std::filesystem::path, TestcasePaths> dict;

    for (const auto &entry :
         std::filesystem::recursive_directory_iterator(root)) {
        if (!entry.is_regular_file()) {
            continue;
        }

        const auto &path = entry.path();

        auto lowercase = [](std::string str) {
            std::ranges::transform(str, str.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            return str;
        };
        const auto extension = lowercase(path.extension().string());

        if (extension != ".in" && extension != ".inp" && extension != ".out") {
            continue;
        }

        const auto key =
            std::filesystem::absolute(path).parent_path() / path.stem();
        auto &testcase = dict[key];

        auto &target = extension == ".out" ? testcase.output : testcase.input;

        if (!target.empty()) {
            throw std::runtime_error(std::format(
                "More than one {} file found for testcase {}",
                extension == ".out" ? "output" : "input", key.string()));
        }

        target = path;
    }
    std::vector<DirTestcasePaths> testcases;

    for (const auto &[key, value] : dict) {
        if (value.input.empty() || value.output.empty()) {
            throw std::runtime_error(std::format(
                "Incomplete testcase {}: missing {} file", key.string(),
                value.input.empty() ? "input" : "output"));
        }
        testcases.push_back(
            {.id = key, .input = value.input, .output = value.output});
    }

    return testcases;
}

Results evaluateTestcase(const Config &config,
                         const std::filesystem::path &input,
                         const std::filesystem::path &output,
                         const std::filesystem::path &binary) {
    Results res = execute(config, input, binary);
    if (res.verdict == Verdict::None) {
        std::string expected = readFileContent(output);
        std::string actual = res.output.value_or("");
        if (normalizeOutput(actual) == normalizeOutput(expected)) {
            res.verdict = Verdict::AC;
        } else {
            res.verdict = Verdict::WA;
        }
    }
    return res;
}

void judgeWithMultipleDirectories(
    const Config &config, const std::vector<DirTestcasePaths> &testcases,
    SubtaskResults &subtask, const std::filesystem::path &binary) {
    auto spin = std::make_unique<spinnercpp::spinner>(
        std::chrono::milliseconds{50}, 14, "", "\033[90mJudging your code ",
        "\033[0m");
    spin->start();
    bool flag = false;
    for (const auto &[id, input, output] : testcases) {
        if (flag) {
            Results res = {.id = id};
            subtask.subresults.push_back(std::move(res));
            continue;
        }
        spin->set_prefix(
            std::format("\033[90mRunning testcase {} ", id.stem().string()));
        Results res = evaluateTestcase(config, input, output, binary);
        res.id = id;

        if (res.verdict != Verdict::AC && !config.partial) {
            flag = true;
        }

        subtask.subresults.push_back(std::move(res));
    }
    spin->stop();
}

} // namespace

JudgeResult judge(const Config &config, const std::filesystem::path &binary) {
    JudgeResult judgeResult;

    if (std::holds_alternative<std::filesystem::path>(config.testcases)) {
        if (config.subtasks.empty()) {
            judgeResult.subresults.push_back(
                {.percentage = 100, .subresults = {}});

            std::vector<DirTestcasePaths> testcases = recursiveFindAllTestcases(
                std::get<std::filesystem::path>(config.testcases));

            judgeWithMultipleDirectories(config, testcases,
                                         judgeResult.subresults.back(), binary);
        } else {
            for (const auto &subtask : config.subtasks) {
                judgeResult.subresults.push_back(
                    {.percentage = subtask.percentage, .subresults = {}});
                std::vector<DirTestcasePaths> testcases;
                for (const auto &dir : subtask.dirs) {
                    testcases.append_range(recursiveFindAllTestcases(dir));
                }
                judgeWithMultipleDirectories(
                    config, testcases, judgeResult.subresults.back(), binary);
            }
        }
    } else {
        judgeResult.subresults.push_back({.percentage = 100, .subresults = {}});
        const auto &paths = std::get<TestcasePaths>(config.testcases);
        auto spin = std::make_unique<spinnercpp::spinner>(
            std::chrono::milliseconds{50}, 14, "", "\033[90mJudging your code ",
            "\033[0m");
        spin->start();

        Results res =
            evaluateTestcase(config, paths.input, paths.output, binary);
        res.id = std::filesystem::absolute(paths.input);
        judgeResult.subresults.back().subresults.push_back(std::move(res));

        spin->stop();
    }

    bool anyExecuted = false;
    judgeResult.verdict = Verdict::AC;
    for (auto &subtask : judgeResult.subresults) {
        if (subtask.subresults.empty()) {
            continue;
        }
        anyExecuted = true;
        subtask.verdict = Verdict::AC;
        int all = 0;
        int ac = 0;
        for (const auto &testcase : subtask.subresults) {
            subtask.verdict = std::max(subtask.verdict, testcase.verdict);
            subtask.peakMemory =
                std::max(subtask.peakMemory, testcase.peakMemory);
            subtask.timeSpent = std::max(subtask.timeSpent, testcase.timeSpent);

            all++;
            if (testcase.verdict == Verdict::AC) {
                ac++;
            }
        }
        if (config.partial) {
            subtask.score = static_cast<double>(ac) / all * 100.0;
        } else {
            subtask.score = subtask.verdict == Verdict::AC ? 100.0 : 0.0;
        }

        judgeResult.verdict = std::max(judgeResult.verdict, subtask.verdict);
        judgeResult.peakMemory =
            std::max(judgeResult.peakMemory, subtask.peakMemory);
        judgeResult.timeSpent =
            std::max(judgeResult.timeSpent, subtask.timeSpent);
        judgeResult.score += (subtask.score * subtask.percentage) / 100.0;
    }
    if (!anyExecuted) {
        judgeResult.verdict = Verdict::None;
    }
    return judgeResult;
}
