#pragma once

#include <string_view>

namespace PlayerbotsAutoGearSelection
{
    // The owner forbids manually selected item levels in every chat route,
    // including the legacy path. Normal quality/reset/match words are still
    // validated by their existing parser. BiS accepts no argument.
    constexpr bool AllowsAutoGearCommandArgument(std::string_view text, bool bis)
    {
        if (bis)
            return text.find_first_not_of(" \t") == std::string_view::npos;
        return text.find_first_of("0123456789") == std::string_view::npos;
    }
}
