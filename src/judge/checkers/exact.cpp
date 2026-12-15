#include "exact.h"
#include "../tokenize.h"
#include <algorithm>
#include <string_view>

namespace exactCheck {
bool check(std::string_view expected, std::string_view actual) {
    return expected == actual;
}
bool checkAll(const Tokenize &expected, const Tokenize &actual) {
    return std::ranges::equal(expected, actual);
}
} // namespace exactCheck
