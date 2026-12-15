#pragma once
#include "../tokenize.h"
#include <string_view>

namespace yesNoCheck {
struct CustomYesNo {
    std::string_view customYes;
    std::string_view customNo;
};
bool check(std::string_view expected, std::string_view actual,
           CustomYesNo customYesNo = {.customYes = "yes", .customNo = "no"});
bool checkAll(const Tokenize &expected, const Tokenize &actual,
              CustomYesNo customYesNo = {.customYes = "yes", .customNo = "no"});
} // namespace yesNoCheck
