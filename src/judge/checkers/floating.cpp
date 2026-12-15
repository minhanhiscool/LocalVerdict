#include "floating.h"
#include "../tokenize.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <optional>
#include <string_view>

namespace {
std::optional<double> toDouble(std::string_view str) {
    double value{};

    const auto [ptr, ec] =
        std::from_chars(str.data(), str.data() + str.size(), value);

    if (ec != std::errc{} || ptr != str.data() + str.size()) {
        return std::nullopt;
    }

    return value;
}

bool compare(double expected, double actual, double eps) {
    if (expected == actual) {
        return true;
    }
    if (!std::isfinite(expected) || !std::isfinite(actual)) {
        return false;
    }
    return std::abs(expected - actual) <=
           eps * std::max({1.0, std::abs(expected), std::abs(actual)});
}
} // namespace

namespace floatingCheck {
bool check(std::string_view expected, std::string_view actual, double eps) {
    std::optional<double> expectedFloat = toDouble(expected);
    std::optional<double> actualFloat = toDouble(actual);
    return expectedFloat && actualFloat &&
           compare(*expectedFloat, *actualFloat, eps);
}
bool checkAll(const Tokenize &expected, const Tokenize &actual, double eps) {
    return std::ranges::equal(
        expected, actual, [eps](std::string_view exp, std::string_view act) {
            return check(exp, act, eps);
        });
}
} // namespace floatingCheck
