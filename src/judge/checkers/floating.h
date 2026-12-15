#pragma once
#include "../tokenize.h"
#include <string_view>

namespace floatingCheck {
bool check(std::string_view expected, std::string_view actual,
           double eps = 1e-6);
bool checkAll(const Tokenize &expected, const Tokenize &actual,
              double eps = 1e-6);
} // namespace floatingCheck
