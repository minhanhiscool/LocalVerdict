#include "judge/checkers/exact.h"
#include "judge/checkers/floating.h"
#include "judge/checkers/yesno.h"
#include "judge/tokenize.h"
#include <catch2/catch_test_macros.hpp>
#include <ranges>
#include <string>
#include <vector>

namespace {

std::vector<std::string> collectTokens(const Tokenize &tok) {
    std::vector<std::string> out;
    for (std::string_view token : tok) {
        out.emplace_back(token);
    }
    return out;
}

} // namespace

TEST_CASE("Tokenize - splits whitespace and handles edge cases",
          "[judge][tokenize]") {
    static_assert(std::ranges::input_range<Tokenize>);

    SECTION("Empty and whitespace-only inputs produce no tokens") {
        Tokenize empty("");
        REQUIRE_FALSE(empty.next().has_value());
        REQUIRE(empty.begin() == empty.end());
        REQUIRE(collectTokens(empty).empty());

        Tokenize spaces(" \f\n\r\t\v  \r\n\t ");
        REQUIRE(spaces.begin() == spaces.end());
        REQUIRE_FALSE(spaces.next().has_value());
        REQUIRE_FALSE(spaces.next().has_value());
    }

    SECTION("Handles all ASCII whitespace delimiters and boundaries") {
        Tokenize tok("  alpha\tbeta\r\ngamma\vdelta\fomega  ");
        REQUIRE(collectTokens(tok) == std::vector<std::string>{"alpha", "beta",
                                                               "gamma", "delta",
                                                               "omega"});

        REQUIRE(tok.next() == "alpha");
        REQUIRE(tok.next() == "beta");
        REQUIRE(tok.next() == "gamma");
        REQUIRE(tok.next() == "delta");
        REQUIRE(tok.next() == "omega");
        REQUIRE_FALSE(tok.next().has_value());
        REQUIRE_FALSE(tok.next().has_value());
    }

    SECTION("Single token without surrounding whitespace") {
        Tokenize tok("42");
        REQUIRE(collectTokens(tok) == std::vector<std::string>{"42"});
        REQUIRE(tok.next() == "42");
        REQUIRE_FALSE(tok.next().has_value());
    }

    SECTION("Iterator pre/post-increment, equality, and multiple passes") {
        const Tokenize tok("one two three");
        auto it1 = tok.begin();
        auto it2 = tok.begin();
        REQUIRE(it1 == it2);
        REQUIRE(*it1 == "one");

        auto prev = it1++;
        REQUIRE(*prev == "one");
        REQUIRE(*it1 == "two");
        REQUIRE_FALSE(it1 == it2);

        ++it2;
        REQUIRE(it1 == it2);
        REQUIRE(*++it1 == "three");
        REQUIRE(++it1 == tok.end());

        // Second pass over the same Tokenize starts fresh from the first token.
        REQUIRE(collectTokens(tok) ==
                std::vector<std::string>{"one", "two", "three"});
    }

    SECTION("Preserves UTF-8 tokens without splitting multibyte sequences") {
        Tokenize tok("xin\tchào\nthế  giới");
        REQUIRE(collectTokens(tok) ==
                std::vector<std::string>{"xin", "chào", "thế", "giới"});
    }
}

TEST_CASE("exactCheck - token equality", "[judge][checkers][exact]") {
    SECTION("Single token check is case-sensitive") {
        REQUIRE(exactCheck::check("hello", "hello"));
        REQUIRE(exactCheck::check("", ""));
        REQUIRE_FALSE(exactCheck::check("Yes", "yes"));
        REQUIRE_FALSE(exactCheck::check("abc", "abcd"));
    }

    SECTION("checkAll ignores whitespace differences but requires matching "
            "tokens") {
        REQUIRE(exactCheck::checkAll(Tokenize("1\t2\r\n3\n"),
                                     Tokenize("  1   2 3  ")));
        REQUIRE(exactCheck::checkAll(Tokenize(""), Tokenize(" \n\t ")));

        REQUIRE_FALSE(exactCheck::checkAll(Tokenize("1 2 3"), Tokenize("1 2")));
        REQUIRE_FALSE(exactCheck::checkAll(Tokenize("1 2"), Tokenize("1 2 3")));
        REQUIRE_FALSE(
            exactCheck::checkAll(Tokenize("1 2 3"), Tokenize("1 9 3")));
    }
}

TEST_CASE("floatingCheck - tolerance and parsing",
          "[judge][checkers][floating]") {
    SECTION("Exact, signed zero, and scientific notation") {
        REQUIRE(floatingCheck::check("3.14", "3.14"));
        REQUIRE(floatingCheck::check("-0.0", "0.0"));
        REQUIRE(floatingCheck::check("0.00125", "1.25e-3"));
        REQUIRE(floatingCheck::check("-42.5", "-4.25e+1"));
    }

    SECTION("Absolute tolerance near zero and relative tolerance for large "
            "values") {
        // Default eps = 1e-6
        REQUIRE(floatingCheck::check("0.0", "5e-7"));
        REQUIRE_FALSE(floatingCheck::check("0.0", "2e-6"));

        REQUIRE(floatingCheck::check("1000000000.0", "1000000500.0"));
        REQUIRE_FALSE(floatingCheck::check("1000000000.0", "1000002000.0"));

        // Custom epsilon
        REQUIRE_FALSE(floatingCheck::check("1.0", "1.0000001", 1e-9));
        REQUIRE(floatingCheck::check("1.0", "1.0000000005", 1e-9));
        REQUIRE(floatingCheck::check("10.0", "10.05", 1e-2));
    }

    SECTION("Malformed tokens, leading plus, infinity, and NaN") {
        REQUIRE_FALSE(floatingCheck::check("1.0", "abc"));
        REQUIRE_FALSE(floatingCheck::check("abc", "1.0"));
        REQUIRE_FALSE(floatingCheck::check("1.0", "1.0abc"));
        REQUIRE_FALSE(floatingCheck::check("", "0.0"));
        // std::from_chars rejects leading '+'
        REQUIRE_FALSE(floatingCheck::check("1.5", "+1.5"));

        REQUIRE(floatingCheck::check("inf", "inf"));
        REQUIRE(floatingCheck::check("-inf", "-inf"));
        REQUIRE_FALSE(floatingCheck::check("inf", "-inf"));
        REQUIRE_FALSE(floatingCheck::check("nan", "nan"));
    }

    SECTION("checkAll compares token sequences") {
        REQUIRE(
            floatingCheck::checkAll(Tokenize("1.0\n2.5\n0.000001"),
                                    Tokenize("1.0000001 2.5000001 1.5e-6")));
        REQUIRE_FALSE(
            floatingCheck::checkAll(Tokenize("1.0 2.0"), Tokenize("1.0")));
        REQUIRE_FALSE(floatingCheck::checkAll(Tokenize("1.0 2.0"),
                                              Tokenize("1.0 2.0 3.0")));
        REQUIRE_FALSE(
            floatingCheck::checkAll(Tokenize("1.0 YES"), Tokenize("1.0 YES")));
    }
}

TEST_CASE("yesNoCheck - yes/no token comparison", "[judge][checkers][yesno]") {
    SECTION("Single token check") {
        REQUIRE(yesNoCheck::check("YES", "yes"));
        REQUIRE(yesNoCheck::check("Yes", "yEs"));
        REQUIRE(yesNoCheck::check("NO", "no"));
        REQUIRE_FALSE(yesNoCheck::check("", ""));
        REQUIRE_FALSE(yesNoCheck::check("YES", "NO"));
        REQUIRE_FALSE(yesNoCheck::check("YES", "YE"));
    }

    SECTION("Single token check with custom values") {
        REQUIRE(yesNoCheck::check(
            "Accept", "aCCepT", {.customYes = "accept", .customNo = "reject"}));
        REQUIRE(
            yesNoCheck::check("1", "1", {.customYes = "1", .customNo = "0"}));
        REQUIRE(yesNoCheck::check("yes", "yES",
                                  {.customYes = "Yes", .customNo = "NO"}));
        REQUIRE_FALSE(yesNoCheck::check(
            "Accept", "rEJECT", {.customYes = "accept", .customNo = "REJECT"}));
        REQUIRE_FALSE(
            yesNoCheck::check("1", "7", {.customYes = "1", .customNo = "0"}));
        REQUIRE_THROWS(yesNoCheck::check(
            "Accept", "Accept", {.customYes = "accept", .customNo = "accept"}));
        REQUIRE_THROWS(yesNoCheck::check(
            "true", "True", {.customYes = "tRue", .customNo = "True"}));
    }

    SECTION("checkAll compares sequences case-insensitively") {
        REQUIRE(yesNoCheck::checkAll(Tokenize("YES\nno\nYes"),
                                     Tokenize("yes NO yEs")));
        REQUIRE_FALSE(
            yesNoCheck::checkAll(Tokenize("YES NO"), Tokenize("yes")));
        REQUIRE_FALSE(
            yesNoCheck::checkAll(Tokenize("YES"), Tokenize("yes no")));
        REQUIRE_FALSE(
            yesNoCheck::checkAll(Tokenize("YES NO"), Tokenize("yes yes")));
    }

    SECTION("checkAll with custom values") {
        const yesNoCheck::CustomYesNo options{.customYes = "accept",
                                              .customNo = "reject"};

        REQUIRE(yesNoCheck::checkAll(Tokenize("Accept\nREJECT\naccept"),
                                     Tokenize("aCCePT reject ACCEPT"),
                                     options));

        REQUIRE_FALSE(yesNoCheck::checkAll(Tokenize("Accept\nReject"),
                                           Tokenize("accept accept"), options));

        REQUIRE_FALSE(yesNoCheck::checkAll(Tokenize("Accept"),
                                           Tokenize("accept reject"), options));

        REQUIRE_FALSE(yesNoCheck::checkAll(Tokenize("Accept\nMaybe"),
                                           Tokenize("accept maybe"), options));

        REQUIRE_THROWS(yesNoCheck::checkAll(
            Tokenize("Accept"), Tokenize("accept"),
            {.customYes = "accept", .customNo = "ACCEPT"}));

        REQUIRE_THROWS(
            yesNoCheck::checkAll(Tokenize(""), Tokenize(""),
                                 {.customYes = "true", .customNo = "TRUE"}));
    }
}
