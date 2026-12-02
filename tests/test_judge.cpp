#include "compile.h"
#include "judge.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {

fs::path createTempDir(std::string_view name) {
    auto dir = fs::temp_directory_path() / name;
    fs::create_directories(dir);
    return dir;
}

fs::path compileHelper(const fs::path &dir, std::string_view filename,
                       std::string_view code) {
    auto srcPath = dir / filename;
    {
        std::ofstream out(srcPath);
        out << code;
    }
    Config compileCfg;
    auto compRes = compile(compileCfg, srcPath);
    REQUIRE(compRes.has_value());
    return compRes->binary;
}

} // namespace

TEST_CASE("judge - Accepted (AC) and whitespace trimming", "[judge]") {
    auto tempDir = createTempDir("grade_test_judge_ac");
    auto inPath = tempDir / "test.in";
    auto outPath = tempDir / "test.out";

    {
        std::ofstream in(inPath);
        in << "15 27\n";
    }

    Config config;
    config.testcases = TestcasePaths{.input = inPath, .output = outPath};

    SECTION("Exact match AC") {
        {
            std::ofstream out(outPath);
            out << "42\n";
        }

        auto binary = compileHelper(
            tempDir, "sol_ac.cpp",
            "#include <iostream>\n"
            "int main() {\n"
            "    int a, b;\n"
            "    if (std::cin >> a >> b) std::cout << (a + b) << \"\\n\";\n"
            "    return 0;\n"
            "}\n");

        auto res = judge(config, binary);
        REQUIRE(res.overallVerdict == Verdict::AC);
        REQUIRE(res.overallScore == Catch::Approx(1.0));
        REQUIRE(res.results.size() == 1);
        REQUIRE(res.results[0].results.size() == 1);
        REQUIRE(res.results[0].verdict == Verdict::AC);
        REQUIRE(res.results[0].score == Catch::Approx(1.0));
        REQUIRE(res.results[0].results[0].verdict == Verdict::AC);
        REQUIRE(res.results[0].results[0].exitStatus == 0);

        std::error_code ec;
        fs::remove(binary, ec);
    }

    SECTION("Whitespace and trailing newline trimming AC") {
        {
            std::ofstream out(outPath);
            out << "hello world\n";
        }

        // Program prints trailing spaces and multiple extra newlines
        auto binary =
            compileHelper(tempDir, "sol_trim.cpp",
                          "#include <iostream>\n"
                          "int main() {\n"
                          "    std::cout << \"hello world   \\n\\n\\n\";\n"
                          "    return 0;\n"
                          "}\n");

        auto res = judge(config, binary);
        REQUIRE(res.overallVerdict == Verdict::AC);
        REQUIRE(res.results.size() == 1);
        REQUIRE(res.results[0].verdict == Verdict::AC);

        std::error_code ec;
        fs::remove(binary, ec);
    }

    fs::remove_all(tempDir);
}

TEST_CASE("judge - Wrong Answer (WA)", "[judge]") {
    auto tempDir = createTempDir("grade_test_judge_wa");
    auto inPath = tempDir / "test.in";
    auto outPath = tempDir / "test.out";

    {
        std::ofstream in(inPath);
        in << "input data\n";
        std::ofstream out(outPath);
        out << "expected output\n";
    }

    Config config;
    config.testcases = TestcasePaths{.input = inPath, .output = outPath};

    auto binary = compileHelper(tempDir, "sol_wa.cpp",
                                "#include <iostream>\n"
                                "int main() {\n"
                                "    std::cout << \"different output\\n\";\n"
                                "    return 0;\n"
                                "}\n");

    auto res = judge(config, binary);
    REQUIRE(res.overallVerdict == Verdict::WA);
    REQUIRE(res.results.size() == 1);
    REQUIRE(res.results[0].results.size() == 1);
    REQUIRE(res.results[0].verdict == Verdict::WA);
    REQUIRE(res.results[0].results[0].verdict == Verdict::WA);

    std::error_code ec;
    fs::remove(binary, ec);
    fs::remove_all(tempDir);
}

TEST_CASE("judge - Time Limit Exceeded (TLE)", "[judge]") {
    auto tempDir = createTempDir("grade_test_judge_tle");
    auto inPath = tempDir / "test.in";
    auto outPath = tempDir / "test.out";

    {
        std::ofstream in(inPath);
        in << "\n";
        std::ofstream out(outPath);
        out << "done\n";
    }

    Config config;
    config.timeLimit = std::chrono::milliseconds(150); // Short time limit
    config.testcases = TestcasePaths{.input = inPath, .output = outPath};

    SECTION("Sleeping past time limit returns TLE promptly") {
        auto binary = compileHelper(
            tempDir, "sol_tle_sleep.cpp",
            "#include <chrono>\n"
            "#include <thread>\n"
            "int main() {\n"
            "    std::this_thread::sleep_for(std::chrono::seconds(5));\n"
            "    return 0;\n"
            "}\n");

        auto start = std::chrono::steady_clock::now();
        auto res = judge(config, binary);
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start);

        REQUIRE(res.overallVerdict == Verdict::TLE);
        REQUIRE(res.results.size() == 1);
        REQUIRE(res.results[0].results.size() == 1);
        REQUIRE(res.results[0].verdict == Verdict::TLE);
        REQUIRE(res.results[0].results[0].verdict == Verdict::TLE);
        REQUIRE(elapsed < std::chrono::milliseconds(2000));

        std::error_code ec;
        fs::remove(binary, ec);
    }

    SECTION("Infinite busy loop returns TLE without hanging") {
        auto binary = compileHelper(tempDir, "sol_tle_loop.cpp",
                                    "int main() {\n"
                                    "    volatile int x = 0;\n"
                                    "    while (true) { x = x + 1; }\n"
                                    "    return 0;\n"
                                    "}\n");

        auto start = std::chrono::steady_clock::now();
        auto res = judge(config, binary);
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start);

        REQUIRE(res.overallVerdict == Verdict::TLE);
        REQUIRE(res.results.size() == 1);
        REQUIRE(res.results[0].results.size() == 1);
        REQUIRE(res.results[0].verdict == Verdict::TLE);
        REQUIRE(res.results[0].results[0].verdict == Verdict::TLE);
        REQUIRE(elapsed < std::chrono::milliseconds(2000));

        std::error_code ec;
        fs::remove(binary, ec);
    }

    fs::remove_all(tempDir);
}

TEST_CASE("judge - Runtime Error (RTE)", "[judge]") {
    auto tempDir = createTempDir("grade_test_judge_rte");
    auto inPath = tempDir / "test.in";
    auto outPath = tempDir / "test.out";

    {
        std::ofstream in(inPath);
        in << "\n";
        std::ofstream out(outPath);
        out << "\n";
    }

    Config config;
    config.testcases = TestcasePaths{.input = inPath, .output = outPath};

    auto binary = compileHelper(tempDir, "sol_rte.cpp",
                                "#include <cstdlib>\n"
                                "int main() {\n"
                                "    return 42;\n"
                                "}\n");

    auto res = judge(config, binary);
    REQUIRE(res.overallVerdict == Verdict::RTE);
    REQUIRE(res.results.size() == 1);
    REQUIRE(res.results[0].results.size() == 1);
    REQUIRE(res.results[0].verdict == Verdict::RTE);
    REQUIRE(res.results[0].results[0].verdict == Verdict::RTE);
    REQUIRE(res.results[0].results[0].exitStatus == 42);

    std::error_code ec;
    fs::remove(binary, ec);
    fs::remove_all(tempDir);
}

TEST_CASE("judge - Memory Limit Exceeded (MLE)", "[judge]") {
    auto tempDir = createTempDir("grade_test_judge_mle");
    auto inPath = tempDir / "test.in";
    auto outPath = tempDir / "test.out";

    {
        std::ofstream in(inPath);
        in << "\n";
        std::ofstream out(outPath);
        out << "\n";
    }

    Config config;
    // Set a very small memory limit (5 MiB)
    config.memoryLimit = MiB(5);
    config.testcases = TestcasePaths{.input = inPath, .output = outPath};

    // Program allocates and touches ~50 MiB of memory
    auto binary = compileHelper(
        tempDir, "sol_mle.cpp",
        "#include <chrono>\n"
        "#include <thread>\n"
        "volatile char *buf;\n"
        "int main() {\n"
        "    const size_t sz = 50 * 1024 * 1024;\n"
        "    buf = new char[sz];\n"
        "    for (size_t i = 0; i < sz; i += 4096) {\n"
        "        buf[i] = 1;\n"
        "    }\n"
        "    std::this_thread::sleep_for(std::chrono::milliseconds(100));\n"
        "    delete[] buf;\n"
        "    return 0;\n"
        "}\n");

    auto res = judge(config, binary);
    REQUIRE(res.overallVerdict == Verdict::MLE);
    REQUIRE(res.results.size() == 1);
    REQUIRE(res.results[0].results.size() == 1);
    REQUIRE(res.results[0].verdict == Verdict::MLE);
    REQUIRE(res.results[0].results[0].verdict == Verdict::MLE);

    std::error_code ec;
    fs::remove(binary, ec);
    fs::remove_all(tempDir);
}

TEST_CASE("judge - Output Limit Exceeded (OLE)", "[judge]") {
    auto tempDir = createTempDir("grade_test_judge_ole");
    auto inPath = tempDir / "test.in";
    auto outPath = tempDir / "test.out";

    {
        std::ofstream in(inPath);
        in << "\n";
        std::ofstream out(outPath);
        out << "short\n";
    }

    Config config;
    // Set a very small output limit (50 bytes)
    config.outputLimit = 50;
    config.testcases = TestcasePaths{.input = inPath, .output = outPath};

    // Program outputs much more than 50 bytes
    auto binary = compileHelper(tempDir, "sol_ole.cpp",
                                "#include <iostream>\n"
                                "int main() {\n"
                                "    for (int i = 0; i < 1000; ++i) {\n"
                                "        std::cout << \"This output definitely "
                                "exceeds the fifty bytes limit!\\n\";\n"
                                "    }\n"
                                "    return 0;\n"
                                "}\n");

    auto res = judge(config, binary);
    REQUIRE(res.overallVerdict == Verdict::OLE);
    REQUIRE(res.overallScore == Catch::Approx(0.0));
    REQUIRE(res.results.size() == 1);
    REQUIRE(res.results[0].results.size() == 1);
    REQUIRE(res.results[0].verdict == Verdict::OLE);
    REQUIRE(res.results[0].results[0].verdict == Verdict::OLE);

    std::error_code ec;
    fs::remove(binary, ec);
    fs::remove_all(tempDir);
}

TEST_CASE("judge - directory testcases without subtasks", "[judge][dir]") {
    auto tempDir = createTempDir("grade_test_judge_dir");
    fs::remove_all(tempDir);
    fs::create_directories(tempDir / "nested");

    auto writeTest = [&](const fs::path &base, std::string_view inExt,
                         std::string_view inData, std::string_view outData) {
        std::ofstream in(base.string() + std::string(inExt));
        in << inData;
        std::ofstream out(base.string() + ".out");
        out << outData;
    };

    // Solution doubles its integer input, but returns 0 for input == 2 to
    // trigger WA on test 02 while passing tests 01 and 03.
    auto binary = compileHelper(
        tempDir, "sol_dir.cpp",
        "#include <iostream>\n"
        "int main() {\n"
        "    int x;\n"
        "    if (std::cin >> x) {\n"
        "        std::cout << (x == 2 ? 0 : x * 2) << '\\n';\n"
        "    }\n"
        "    return 0;\n"
        "}\n");

    SECTION("All AC across .in, .inp, and nested subdirectories") {
        auto tcDir = tempDir / "all_ac";
        fs::create_directories(tcDir / "sub");
        writeTest(tcDir / "01", ".in", "3\n", "6\n");
        writeTest(tcDir / "02", ".INP", "5\n", "10\n");
        writeTest(tcDir / "sub" / "03", ".inp", "7\n", "14\n");

        Config config;
        config.testcases = tcDir;

        auto res = judge(config, binary);
        REQUIRE(res.overallVerdict == Verdict::AC);
        REQUIRE(res.overallScore == Catch::Approx(1.0));
        REQUIRE(res.results.size() == 1);
        REQUIRE(res.results[0].percentage == 100);
        REQUIRE(res.results[0].score == Catch::Approx(1.0));
        REQUIRE(res.results[0].verdict == Verdict::AC);
        REQUIRE(res.results[0].results.size() == 3);
        for (const auto &r : res.results[0].results) {
            REQUIRE(r.verdict == Verdict::AC);
        }
    }

    SECTION("Fail-fast stops after first failure when partial is false") {
        auto tcDir = tempDir / "fail_fast";
        fs::create_directories(tcDir);
        writeTest(tcDir / "01", ".in", "1\n", "2\n");
        writeTest(tcDir / "02", ".in", "2\n", "4\n"); // fails
        writeTest(tcDir / "03", ".in", "3\n", "6\n"); // should be skipped

        Config config;
        config.testcases = tcDir;
        config.partial = false;

        auto res = judge(config, binary);
        REQUIRE(res.overallVerdict == Verdict::WA);
        REQUIRE(res.overallScore == Catch::Approx(0.0));
        REQUIRE(res.results.size() == 1);
        REQUIRE(res.results[0].verdict == Verdict::WA);
        REQUIRE(res.results[0].score == Catch::Approx(0.0));
        REQUIRE(res.results[0].results.size() == 3);
        REQUIRE(res.results[0].results[0].verdict == Verdict::AC);
        REQUIRE(res.results[0].results[1].verdict == Verdict::WA);
        REQUIRE(res.results[0].results[2].verdict == Verdict::None);
    }

    SECTION("Partial scoring evaluates all tests and scores fraction of AC") {
        auto tcDir = tempDir / "partial";
        fs::create_directories(tcDir);
        writeTest(tcDir / "01", ".in", "1\n", "2\n");
        writeTest(tcDir / "02", ".in", "2\n", "4\n"); // fails
        writeTest(tcDir / "03", ".in", "3\n", "6\n");

        Config config;
        config.testcases = tcDir;
        config.partial = true;

        auto res = judge(config, binary);
        REQUIRE(res.overallVerdict == Verdict::WA);
        REQUIRE(res.overallScore == Catch::Approx(2.0 / 3.0));
        REQUIRE(res.results.size() == 1);
        REQUIRE(res.results[0].verdict == Verdict::WA);
        REQUIRE(res.results[0].score == Catch::Approx(2.0 / 3.0));
        REQUIRE(res.results[0].results.size() == 3);
        REQUIRE(res.results[0].results[0].verdict == Verdict::AC);
        REQUIRE(res.results[0].results[1].verdict == Verdict::WA);
        REQUIRE(res.results[0].results[2].verdict == Verdict::AC);
    }

    SECTION("Empty directory yields Verdict::None and 0.0 score") {
        auto emptyDir = tempDir / "empty";
        fs::create_directories(emptyDir);

        Config config;
        config.testcases = emptyDir;

        auto res = judge(config, binary);
        REQUIRE(res.overallVerdict == Verdict::None);
        REQUIRE(res.overallScore == Catch::Approx(0.0));
        REQUIRE(res.results.size() == 1);
        REQUIRE(res.results[0].results.empty());
    }

    SECTION("Error cases for invalid/incomplete testcase directories") {
        Config missingDirCfg;
        missingDirCfg.testcases = tempDir / "does_not_exist";
        REQUIRE_THROWS_AS(judge(missingDirCfg, binary), std::runtime_error);

        auto incompleteDir = tempDir / "incomplete";
        fs::create_directories(incompleteDir);
        {
            std::ofstream in(incompleteDir / "01.in");
            in << "1\n";
        }
        Config incompleteCfg;
        incompleteCfg.testcases = incompleteDir;
        REQUIRE_THROWS_AS(judge(incompleteCfg, binary), std::runtime_error);

        auto dupDir = tempDir / "duplicate";
        fs::create_directories(dupDir);
        {
            std::ofstream in1(dupDir / "01.in");
            std::ofstream in2(dupDir / "01.inp");
            std::ofstream out(dupDir / "01.out");
        }
        Config dupCfg;
        dupCfg.testcases = dupDir;
        REQUIRE_THROWS_AS(judge(dupCfg, binary), std::runtime_error);
    }

    std::error_code ec;
    fs::remove(binary, ec);
    fs::remove_all(tempDir);
}

TEST_CASE("judge - subtasks scoring and partial modes", "[judge][subtasks]") {
    auto tempDir = createTempDir("grade_test_judge_subtasks");
    fs::remove_all(tempDir);

    auto testsDir = tempDir / "tests";
    auto sub1Dir = testsDir / "sub1";
    auto sub2aDir = testsDir / "sub2a";
    auto sub2bDir = testsDir / "sub2b";
    fs::create_directories(sub1Dir);
    fs::create_directories(sub2aDir);
    fs::create_directories(sub2bDir);

    auto writeTest = [](const fs::path &dir, std::string_view name,
                        std::string_view inData, std::string_view outData) {
        std::ofstream in(dir / (std::string(name) + ".in"));
        in << inData;
        std::ofstream out(dir / (std::string(name) + ".out"));
        out << outData;
    };

    // Subtask 1 (40%): 2 passing tests
    writeTest(sub1Dir, "01", "1\n", "2\n");
    writeTest(sub1Dir, "02", "3\n", "6\n");

    // Subtask 2 (60% across two dirs): 1 failing test + 1 passing test
    writeTest(sub2aDir, "01", "2\n", "4\n"); // fails (sol prints 0)
    writeTest(sub2bDir, "02", "5\n", "10\n");

    auto configFile = tempDir / "config.json";
    {
        std::ofstream out(configFile);
        out << R"({
            "testcase_dir": "tests",
            "subtasks": [
                { "dirs": "sub1", "percentage": 40 },
                { "dirs": ["sub2a", "sub2b"], "percentage": 60 }
            ]
        })";
    }

    auto binary = compileHelper(
        tempDir, "sol_subtasks.cpp",
        "#include <iostream>\n"
        "int main() {\n"
        "    int x;\n"
        "    if (std::cin >> x) {\n"
        "        std::cout << (x == 2 ? 0 : x * 2) << '\\n';\n"
        "    }\n"
        "    return 0;\n"
        "}\n");

    SECTION("Non-partial scores full passed subtasks and fails fast per subtask") {
        Config config;
        REQUIRE_NOTHROW(parseConfigFile(config, configFile));
        config.partial = false;

        auto res = judge(config, binary);
        REQUIRE(res.overallVerdict == Verdict::WA);
        REQUIRE(res.overallScore == Catch::Approx(0.4));
        REQUIRE(res.results.size() == 2);

        REQUIRE(res.results[0].percentage == 40);
        REQUIRE(res.results[0].verdict == Verdict::AC);
        REQUIRE(res.results[0].score == Catch::Approx(1.0));
        REQUIRE(res.results[0].results.size() == 2);
        REQUIRE(res.results[0].results[0].verdict == Verdict::AC);
        REQUIRE(res.results[0].results[1].verdict == Verdict::AC);

        REQUIRE(res.results[1].percentage == 60);
        REQUIRE(res.results[1].verdict == Verdict::WA);
        REQUIRE(res.results[1].score == Catch::Approx(0.0));
        REQUIRE(res.results[1].results.size() == 2);
        REQUIRE(res.results[1].results[0].verdict == Verdict::WA);
        REQUIRE(res.results[1].results[1].verdict == Verdict::None);
    }

    SECTION("Partial mode runs all tests in every subtask and sums weighted fractions") {
        Config config;
        REQUIRE_NOTHROW(parseConfigFile(config, configFile));
        config.partial = true;

        auto res = judge(config, binary);
        REQUIRE(res.overallVerdict == Verdict::WA);
        REQUIRE(res.overallScore == Catch::Approx(0.7));
        REQUIRE(res.results.size() == 2);

        REQUIRE(res.results[0].verdict == Verdict::AC);
        REQUIRE(res.results[0].score == Catch::Approx(1.0));

        REQUIRE(res.results[1].verdict == Verdict::WA);
        REQUIRE(res.results[1].score == Catch::Approx(0.5));
        REQUIRE(res.results[1].results[0].verdict == Verdict::WA);
        REQUIRE(res.results[1].results[1].verdict == Verdict::AC);
    }

    SECTION("All subtasks passing yields AC and 1.0 overallScore") {
        writeTest(sub2aDir, "01", "4\n", "8\n");

        Config config;
        REQUIRE_NOTHROW(parseConfigFile(config, configFile));

        auto res = judge(config, binary);
        REQUIRE(res.overallVerdict == Verdict::AC);
        REQUIRE(res.overallScore == Catch::Approx(1.0));
        REQUIRE(res.results[0].score == Catch::Approx(1.0));
        REQUIRE(res.results[1].score == Catch::Approx(1.0));
    }

    std::error_code ec;
    fs::remove(binary, ec);
    fs::remove_all(tempDir);
}
