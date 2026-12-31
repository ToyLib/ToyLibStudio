#pragma once
#include "Utils/LuaTokens.h"

namespace toy::kit::gear {
struct LuaSource : toy::lua::LuaTokens
{
    std::string error;
    int errorLine{};

    void SetDiagnostic(std::string message)
    {
        error = std::move(message);
        errorLine = 0;
        if (error.starts_with("script:"))
        {
            std::from_chars(error.data() + 7, error.data() + error.size(), errorLine);
        }
    }
};
}
