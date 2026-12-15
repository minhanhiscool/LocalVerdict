#include "display.h"
#include "judge/judge.h"
#include "parseConfig.h"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#if defined(_WIN32)
#include <io.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace {

class StdoutCapture {
public:
    StdoutCapture() {
        std::fflush(stdout);

        tmpFile_.reset(std::tmpfile());
        if (!tmpFile_) {
            throw std::runtime_error("Failed to create temporary file");
        }

#if defined(_WIN32)
        savedFd_ = _dup(_fileno(stdout));
        if (savedFd_ == -1) {
            cleanup();
            throw std::runtime_error("Failed to duplicate stdout");
        }

        if (_dup2(_fileno(tmpFile_.get()), _fileno(stdout)) == -1) {
            cleanup();
            throw std::runtime_error("Failed to redirect stdout");
        }
#else
        savedFd_ = dup(STDOUT_FILENO);
        if (savedFd_ == -1) {
            cleanup();
            throw std::runtime_error("Failed to duplicate stdout");
        }

        if (dup2(fileno(tmpFile_.get()), STDOUT_FILENO) == -1) {
            cleanup();
            throw std::runtime_error("Failed to redirect stdout");
        }
#endif
    }

    ~StdoutCapture() { cleanup(); }

    StdoutCapture(const StdoutCapture &) = delete;
    StdoutCapture(StdoutCapture &&) = delete;
    StdoutCapture &operator=(const StdoutCapture &) = delete;
    StdoutCapture &operator=(StdoutCapture &&) = delete;

    std::string finish() {
        std::fflush(stdout);
        restore();
        if (!tmpFile_) {
            return "";
        }
        if (std::fseek(tmpFile_.get(), 0, SEEK_SET) != 0) {
            throw std::runtime_error("Failed to rewind temporary file");
        }
        std::string output;
        std::array<char, 4096> buf{};
        std::size_t n = 0;
        while ((n = std::fread(buf.data(), 1, buf.size(), tmpFile_.get())) >
               0) {
            output.append(buf.data(), n);
        }
        tmpFile_.reset();
        return output;
    }

private:
    void restore() noexcept {
        if (savedFd_ != -1) {
            std::fflush(stdout);
#if defined(_WIN32)
            _dup2(savedFd_, _fileno(stdout));
            _close(savedFd_);
#else
            dup2(savedFd_, STDOUT_FILENO);
            close(savedFd_);
#endif
            savedFd_ = -1;
        }
    }

    struct FileCloser {
        void operator()(std::FILE *file) const noexcept {
            if (file != nullptr) {
                std::fclose(file);
            }
        }
    };

    using FilePtr = std::unique_ptr<std::FILE, FileCloser>;

    FilePtr tmpFile_{nullptr};
    int savedFd_{-1};

    void cleanup() noexcept {
        restore();

        if (tmpFile_) {
            tmpFile_.reset();
        }
    }
};

std::string captureDisplay(const JudgeResult &judgeResult,
                           const Config &config) {
    StdoutCapture cap;
    display(judgeResult, config);
    return cap.finish();
}

struct Osc8Link {
    std::string uri;
    std::string text;
};

std::vector<Osc8Link> extractOsc8Links(std::string_view output) {
    std::vector<Osc8Link> links;
    constexpr std::string_view startPrefix = "\033]8;;";
    constexpr std::string_view st = "\033\\";
    constexpr std::string_view endLink = "\033]8;;\033\\";

    std::size_t pos = 0;
    while (pos < output.size()) {
        auto start = output.find(startPrefix, pos);
        if (start == std::string_view::npos) {
            break;
        }
        auto uriStart = start + startPrefix.size();
        auto uriEnd = output.find(st, uriStart);
        REQUIRE(uriEnd != std::string_view::npos);
        std::string uri(output.substr(uriStart, uriEnd - uriStart));

        auto textStart = uriEnd + st.size();
        auto textEnd = output.find(endLink, textStart);
        REQUIRE(textEnd != std::string_view::npos);
        std::string text(output.substr(textStart, textEnd - textStart));

        links.push_back({.uri = std::move(uri), .text = std::move(text)});
        pos = textEnd + endLink.size();
    }
    return links;
}

bool isValidUriPathChar(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
           c == '~' || c == '/' || c == ':';
}

bool isUppercaseHex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F');
}

void requireValidFileUri(std::string_view uri) {
#if defined(_WIN32)
    REQUIRE(uri.starts_with("file://"));
    std::string_view pathPart =
        uri.starts_with("file:///") ? uri.substr(8) : uri.substr(7);
#else
    REQUIRE(uri.starts_with("file:///"));
    std::string_view pathPart = uri.substr(7);
#endif
    REQUIRE_FALSE(pathPart.empty());

    for (std::size_t i = 0; i < pathPart.size(); ++i) {
        const char ch = pathPart[i];
        if (ch == '%') {
            REQUIRE(i + 2 < pathPart.size());
            REQUIRE(isUppercaseHex(pathPart[i + 1]));
            REQUIRE(isUppercaseHex(pathPart[i + 2]));
            i += 2;
        } else {
            REQUIRE(isValidUriPathChar(static_cast<unsigned char>(ch)));
        }
    }
}

std::string percentDecode(std::string_view encoded) {
    auto hexVal = [](char c) -> unsigned int {
        if (c >= '0' && c <= '9') {
            return static_cast<unsigned int>(c - '0');
        }
        return static_cast<unsigned int>(c - 'A' + 10);
    };
    std::string decoded;
    decoded.reserve(encoded.size());
    for (std::size_t i = 0; i < encoded.size(); ++i) {
        if (encoded[i] == '%' && i + 2 < encoded.size()) {
            unsigned int val =
                (hexVal(encoded[i + 1]) << 4U) | hexVal(encoded[i + 2]);
            decoded += static_cast<char>(val);
            i += 2;
        } else {
            decoded += encoded[i];
        }
    }
    return decoded;
}

std::string stripTerminalSequences(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    std::size_t i = 0;
    while (i < s.size()) {
        if (s[i] == '\033' && i + 1 < s.size()) {
            if (s[i + 1] == '[') {
                // CSI sequence ending in final byte 0x40..0x7E
                i += 2;
                while (i < s.size() &&
                       (static_cast<unsigned char>(s[i]) < 0x40 ||
                        static_cast<unsigned char>(s[i]) > 0x7E)) {
                    ++i;
                }
                if (i < s.size()) {
                    ++i;
                }
                continue;
            }
            if (s[i + 1] == ']') {
                // OSC sequence terminated by ST (\033\\)
                auto end = s.find("\033\\", i + 2);
                if (end != std::string_view::npos) {
                    i = end + 2;
                    continue;
                }
            }
        }
        out += s[i];
        ++i;
    }
    return out;
}

std::vector<std::string> splitLines(std::string_view s) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start < s.size()) {
        auto end = s.find('\n', start);
        if (end == std::string_view::npos) {
            lines.emplace_back(s.substr(start));
            break;
        }
        lines.emplace_back(s.substr(start, end - start));
        start = end + 1;
    }
    return lines;
}

std::vector<std::size_t> findSeparatorColumns(std::string_view line) {
    std::vector<std::size_t> cols;
    std::size_t pos = 0;
    while ((pos = line.find("  |  ", pos)) != std::string_view::npos) {
        cols.push_back(pos);
        pos += 5;
    }
    return cols;
}

} // namespace

TEST_CASE("display - single testcase mode output correctness", "[display]") {
    Config config;
    config.testcases = TestcasePaths{.input = "/tmp/sample_dir/01.in",
                                     .output = "/tmp/sample_dir/01.out"};

    JudgeResult res;
    res.verdict = Verdict::AC;
    res.score = 100.0;
    res.timeSpent = std::chrono::milliseconds(42);
    res.peakMemory = 2048; // 2.00 KiB
    res.subresults.push_back(SubtaskResults{
        .percentage = 100,
        .score = 100.0,
        .timeSpent = std::chrono::milliseconds(42),
        .peakMemory = 2048,
        .verdict = Verdict::AC,
        .subresults =
            {
                Results{
                    .id = "/tmp/sample_dir/01.in",
                    .timeSpent = std::chrono::milliseconds(42),
                    .peakMemory = 2048,
                    .exitStatus = 0,
                    .verdict = Verdict::AC,
                },
            },
    });

    std::string raw = captureDisplay(res, config);
    auto plainLines = splitLines(stripTerminalSequences(raw));

    REQUIRE(plainLines.size() == 3);
    REQUIRE(plainLines[0] ==
            "Verdict: Accepted  |  Score: 100.00  |  Time Taken: 42ms  |  Peak "
            "Memory: 2.00KiB");
    REQUIRE(plainLines[1] == std::string(80, '-'));
    REQUIRE(plainLines[2] ==
            "Testcase: 01  |  Verdict: Accepted  |  Exit Code: 0  |  Time "
            "Taken: 42ms  |  Peak Memory: 2.00KiB");
}

TEST_CASE("display - all verdict strings and ANSI formatting", "[display]") {
    struct VerdictCase {
        Verdict verdict;
        std::string expectedAnsi;
        std::string expectedPlain;
    };

    const std::vector<VerdictCase> cases = {
        {.verdict = Verdict::AC,
         .expectedAnsi = "\033[32mAccepted\033[39m",
         .expectedPlain = "Accepted"},
        {.verdict = Verdict::WA,
         .expectedAnsi = "\033[31mWrong Answer\033[39m",
         .expectedPlain = "Wrong Answer"},
        {.verdict = Verdict::TLE,
         .expectedAnsi = "\033[33mTime Limit Error\033[39m",
         .expectedPlain = "Time Limit Error"},
        {.verdict = Verdict::MLE,
         .expectedAnsi = "\033[33mMemory Limit Error\033[39m",
         .expectedPlain = "Memory Limit Error"},
        {.verdict = Verdict::OLE,
         .expectedAnsi = "\033[33mOutput Limit Error\033[39m",
         .expectedPlain = "Output Limit Error"},
        {.verdict = Verdict::RTE,
         .expectedAnsi = "\033[33mRuntime Error\033[39m",
         .expectedPlain = "Runtime Error"},
        {.verdict = Verdict::None,
         .expectedAnsi = "\033[90mNone\033[39m",
         .expectedPlain = "None"},
    };

    Config config;
    config.testcases = fs::path("/tmp/verdicts");

    JudgeResult res;
    res.verdict = Verdict::RTE;
    res.score = 100.0 / 7.0;
    res.timeSpent = std::chrono::milliseconds(1500);
    res.peakMemory = 1536;

    SubtaskResults sub;
    sub.percentage = 100;
    sub.score = 100.0 / 7.0;
    sub.timeSpent = std::chrono::milliseconds(1500);
    sub.peakMemory = 1536;
    sub.verdict = Verdict::RTE;

    for (std::size_t i = 0; i < cases.size(); ++i) {
        sub.subresults.push_back(Results{
            .id = fs::path("/tmp/verdicts") / ("case_" + std::to_string(i)),
            .timeSpent = std::chrono::milliseconds(10 * (i + 1)),
            .peakMemory = 1024 * (i + 1),
            .exitStatus = cases[i].verdict == Verdict::RTE ? 139 : 0,
            .verdict = cases[i].verdict,
        });
    }
    res.subresults.push_back(sub);

    std::string raw = captureDisplay(res, config);
    auto plainLines = splitLines(stripTerminalSequences(raw));

    REQUIRE(plainLines.size() == 2 + cases.size());
    for (std::size_t i = 0; i < cases.size(); ++i) {
        REQUIRE(raw.find(cases[i].expectedAnsi) != std::string::npos);
        REQUIRE(plainLines[2 + i].find("Verdict: " + cases[i].expectedPlain) !=
                std::string::npos);
    }
}

TEST_CASE("display - URL handling and OSC 8 hyperlink validity", "[display]") {
    Config config;
    config.testcases = fs::path("/tmp/url_tests");

    JudgeResult res;
    res.verdict = Verdict::AC;
    res.score = 100.0;
    res.timeSpent = std::chrono::milliseconds(10);
    res.peakMemory = 1024;

    const std::vector<fs::path> testcaseIds = {
        "/tmp/dir with spaces/hash#question?pct%amp&plus+/01",
        "/tmp/colon:dir/[bracket]/tệp thử/case_utf8",
        fs::path("relative/sub/../dir/case_rel"),
        fs::path("bare_name"),
    };

    SubtaskResults sub;
    sub.percentage = 100;
    sub.score = 100.0;
    sub.verdict = Verdict::AC;
    for (const auto &id : testcaseIds) {
        sub.subresults.push_back(Results{
            .id = id,
            .timeSpent = std::chrono::milliseconds(10),
            .peakMemory = 1024,
            .exitStatus = 0,
            .verdict = Verdict::AC,
        });
    }
    res.subresults.push_back(sub);

    std::string raw = captureDisplay(res, config);
    auto links = extractOsc8Links(raw);

    REQUIRE(links.size() == testcaseIds.size());
    for (std::size_t i = 0; i < testcaseIds.size(); ++i) {
        requireValidFileUri(links[i].uri);

        // Link text must be exact stem without trailing padding spaces
        REQUIRE(links[i].text == testcaseIds[i].stem().generic_string());

        // Decoded URI path matches absolute(parent_path())
#if defined(_WIN32)
        std::string_view uriPath =
            links[i].uri.starts_with("file:///")
                ? std::string_view(links[i].uri).substr(8)
                : std::string_view(links[i].uri).substr(7);
#else
        std::string_view uriPath = std::string_view(links[i].uri).substr(7);
#endif
        const auto parent = testcaseIds[i].parent_path();
        std::string expectedPath =
            (parent.empty() ? fs::current_path() : fs::absolute(parent))
                .generic_string();
        REQUIRE(percentDecode(uriPath) == expectedPath);
    }
}

TEST_CASE("display - subtasks score, time, memory, and per-testcase metrics",
          "[display]") {
    Config config;
    config.testcases = fs::path("/tmp/subtask_proj");
    config.subtasks = {
        Subtask{.dirs = {"sub1"}, .percentage = 40},
        Subtask{.dirs = {"sub2"}, .percentage = 60},
    };

    JudgeResult res;
    res.verdict = Verdict::WA;
    res.score = 70.0;
    res.timeSpent = std::chrono::milliseconds(350);
    res.peakMemory = 512 * 1024; // 512.00 KiB

    SubtaskResults sub1{
        .percentage = 40,
        .score = 100.0,
        .timeSpent = std::chrono::milliseconds(120),
        .peakMemory = 128 * 1024, // 128.00 KiB
        .verdict = Verdict::AC,
        .subresults =
            {
                Results{
                    .id = "/tmp/subtask_proj/sub1/t1",
                    .timeSpent = std::chrono::milliseconds(45),
                    .peakMemory = 65536, // 64.00 KiB
                    .exitStatus = 0,
                    .verdict = Verdict::AC,
                },
                Results{
                    .id = "/tmp/subtask_proj/sub1/t2",
                    .timeSpent = std::chrono::milliseconds(120),
                    .peakMemory = 131072, // 128.00 KiB
                    .exitStatus = 0,
                    .verdict = Verdict::AC,
                },
            },
    };

    SubtaskResults sub2{
        .percentage = 60,
        .score = 50.0,
        .timeSpent = std::chrono::milliseconds(350),
        .peakMemory = 512 * 1024, // 512.00 KiB
        .verdict = Verdict::WA,
        .subresults =
            {
                Results{
                    .id = "/tmp/subtask_proj/sub2/alpha",
                    .timeSpent = std::chrono::milliseconds(350),
                    .peakMemory = 524288, // 512.00 KiB
                    .exitStatus = 0,
                    .verdict = Verdict::WA,
                },
                Results{
                    .id = "/tmp/subtask_proj/sub2/beta",
                    .timeSpent = std::chrono::milliseconds(9),
                    .peakMemory = 1536, // 1.50 KiB
                    .exitStatus = 0,
                    .verdict = Verdict::AC,
                },
            },
    };

    res.subresults = {sub1, sub2};

    std::string raw = captureDisplay(res, config);
    auto lines = splitLines(stripTerminalSequences(raw));

    REQUIRE(lines.size() == 12);
    REQUIRE(lines[0] ==
            "Verdict: Wrong Answer  |  Score: 70.00  |  Time Taken: 350ms  |  "
            "Peak Memory: 512.00KiB");
    REQUIRE(lines[1] == std::string(80, '-'));

    // Subtask 1
    REQUIRE(lines[2] ==
            "Subtask 1: Verdict: Accepted  |  Score: 100.00  |  Time Taken: "
            "120ms  |  Peak Memory: 128.00KiB");
    REQUIRE(lines[3] == std::string(40, '-'));
    REQUIRE(lines[4] ==
            "Testcase 1: t1  |  Verdict: Accepted  |  Exit Code: 0  |  Time "
            "Taken: 45ms   |  Peak Memory: 64.00KiB");
    REQUIRE(lines[5] ==
            "Testcase 2: t2  |  Verdict: Accepted  |  Exit Code: 0  |  Time "
            "Taken: 120ms  |  Peak Memory: 128.00KiB");
    REQUIRE(lines[6] == std::string(40, '-'));

    // Subtask 2
    REQUIRE(lines[7] ==
            "Subtask 2: Verdict: Wrong Answer  |  Score: 50.00  |  Time Taken: "
            "350ms  |  Peak Memory: 512.00KiB");
    REQUIRE(lines[8] == std::string(40, '-'));
    REQUIRE(lines[9] ==
            "Testcase 1: alpha  |  Verdict: Wrong Answer  |  Exit Code: 0  |  "
            "Time Taken: 350ms  |  Peak Memory: 512.00KiB");
    REQUIRE(lines[10] ==
            "Testcase 2: beta   |  Verdict: Accepted      |  Exit Code: 0  |  "
            "Time Taken: 9ms    |  Peak Memory: 1.50KiB");
    REQUIRE(lines[11] == std::string(40, '-'));
}

TEST_CASE("display - alignment correctness across varying field widths",
          "[display]") {
    Config config;
    config.testcases = fs::path("/tmp/align");

    JudgeResult res;
    res.verdict = Verdict::MLE;
    res.score = 25.0;
    res.timeSpent = std::chrono::milliseconds(1500);
    res.peakMemory = 1048576;

    SubtaskResults sub;
    sub.percentage = 100;
    sub.score = 25.0;
    sub.timeSpent = std::chrono::milliseconds(1500);
    sub.peakMemory = 1048576;
    sub.verdict = Verdict::MLE;

    // 11 testcases to verify 1-digit -> 2-digit counter transition ("Testcase
    // 9" vs "Testcase 10"), plus short/long filenames, verdicts, exit codes,
    // times.
    const std::vector<Results> cases = {
        {.id = "/tmp/align/a",
         .timeSpent = std::chrono::milliseconds(1),
         .peakMemory = 1024,
         .exitStatus = 0,
         .verdict = Verdict::AC},
        {.id = "/tmp/align/very_long_testcase_name",
         .timeSpent = std::chrono::milliseconds(1500),
         .peakMemory = 1048576,
         .exitStatus = 139,
         .verdict = Verdict::MLE},
        {.id = "/tmp/align/mid",
         .timeSpent = std::chrono::milliseconds(25),
         .peakMemory = 2048,
         .exitStatus = -1,
         .verdict = Verdict::RTE},
        {.id = "/tmp/align/t4",
         .timeSpent = std::chrono::milliseconds(99),
         .peakMemory = 512,
         .exitStatus = 0,
         .verdict = Verdict::None},
        {.id = "/tmp/align/t5",
         .timeSpent = std::chrono::milliseconds(100),
         .peakMemory = 4096,
         .exitStatus = 0,
         .verdict = Verdict::WA},
        {.id = "/tmp/align/t6",
         .timeSpent = std::chrono::milliseconds(300),
         .peakMemory = 8192,
         .exitStatus = 0,
         .verdict = Verdict::TLE},
        {.id = "/tmp/align/t7",
         .timeSpent = std::chrono::milliseconds(42),
         .peakMemory = 16384,
         .exitStatus = 0,
         .verdict = Verdict::OLE},
        {.id = "/tmp/align/t8",
         .timeSpent = std::chrono::milliseconds(7),
         .peakMemory = 1024,
         .exitStatus = 0,
         .verdict = Verdict::AC},
        {.id = "/tmp/align/t9",
         .timeSpent = std::chrono::milliseconds(8),
         .peakMemory = 1024,
         .exitStatus = 1,
         .verdict = Verdict::RTE},
        {.id = "/tmp/align/t10",
         .timeSpent = std::chrono::milliseconds(12),
         .peakMemory = 1024,
         .exitStatus = 0,
         .verdict = Verdict::AC},
        {.id = "/tmp/align/longest_name_at_double_digit_index",
         .timeSpent = std::chrono::milliseconds(2),
         .peakMemory = 1024,
         .exitStatus = 0,
         .verdict = Verdict::AC},
    };
    sub.subresults = cases;
    res.subresults.push_back(sub);

    std::string raw = captureDisplay(res, config);
    auto lines = splitLines(stripTerminalSequences(raw));
    REQUIRE(lines.size() == 2 + cases.size());

    auto expectedCols = findSeparatorColumns(lines[2]);
    REQUIRE(expectedCols.size() == 4);

    for (std::size_t i = 2; i < lines.size(); ++i) {
        auto cols = findSeparatorColumns(lines[i]);
        REQUIRE(cols == expectedCols);
    }
}

TEST_CASE("display - handles empty results without crashing", "[display]") {
    SECTION("Empty directory mode") {
        Config config;
        config.testcases = fs::path("/tmp/empty_dir");
        JudgeResult res;
        res.subresults.push_back(
            SubtaskResults{.percentage = 100, .subresults = {}});

        std::string raw = captureDisplay(res, config);
        auto lines = splitLines(stripTerminalSequences(raw));
        REQUIRE(lines.size() == 2);
    }

    SECTION("Completely empty JudgeResult in directory and single modes") {
        Config dirCfg;
        dirCfg.testcases = fs::path("/tmp/empty_dir");
        JudgeResult emptyRes;
        REQUIRE_NOTHROW(captureDisplay(emptyRes, dirCfg));

        Config singleCfg;
        singleCfg.testcases =
            TestcasePaths{.input = "/tmp/a.in", .output = "/tmp/a.out"};
        REQUIRE_NOTHROW(captureDisplay(emptyRes, singleCfg));
    }
}
