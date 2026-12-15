#pragma once
#include "../tokenize.h"
#include <string_view>

namespace exactCheck {
bool check(std::string_view expected, std::string_view actual);
bool checkAll(const Tokenize &expected, const Tokenize &actual);
} // namespace exactCheck
