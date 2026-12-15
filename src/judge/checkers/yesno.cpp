#include "yesno.h"
#include "../tokenize.h"
#include <algorithm>
#include <cctype>
#include <ranges>
#include <stdexcept>
#include <string_view>

namespace {
auto toLowerStr(std::string_view str) {
    return str | std::views::transform([](unsigned char c) {
               return static_cast<char>(std::tolower(c));
           });
}

bool isYesNo(std::string_view str, std::string_view yes, std::string_view no) {
    const auto lower = toLowerStr(str);
    const auto yesCheck = toLowerStr(yes);
    const auto noCheck = toLowerStr(no);

    return std::ranges::equal(lower, yesCheck) ||
           std::ranges::equal(lower, noCheck);
}
void validate(const yesNoCheck::CustomYesNo &customYesNo) {
    if (std::ranges::equal(toLowerStr(customYesNo.customYes),
                           toLowerStr(customYesNo.customNo))) {
        throw std::invalid_argument("Yes and no values must differ");
    }
}
} // namespace

namespace yesNoCheck {
bool check(std::string_view expected, std::string_view actual,
           CustomYesNo customYesNo) {
    validate(customYesNo);
    return isYesNo(expected, customYesNo.customYes, customYesNo.customNo) &&
           isYesNo(actual, customYesNo.customYes, customYesNo.customNo) &&
           std::ranges::equal(toLowerStr(expected), toLowerStr(actual));
}
bool checkAll(const Tokenize &expected, const Tokenize &actual,
              CustomYesNo customYesNo) {
    if (std::ranges::equal(toLowerStr(customYesNo.customYes),
                           toLowerStr(customYesNo.customNo))) {
        throw std::invalid_argument("Yes and no values must differ");
    }
    return std::ranges::equal(
        expected, actual,
        [customYesNo](std::string_view exp, std::string_view act) {
            return isYesNo(exp, customYesNo.customYes, customYesNo.customNo) &&
                   isYesNo(act, customYesNo.customYes, customYesNo.customNo) &&
                   std::ranges::equal(toLowerStr(exp), toLowerStr(act));
        });
}
} // namespace yesNoCheck
