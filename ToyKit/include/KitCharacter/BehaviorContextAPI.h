#pragma once
#include <span>
#include <string>
#include <string_view>

namespace toy::kit::runtime {
struct BehaviorContextMethod
{
    const char* name;
    std::string_view parameters;
    std::string_view annotations;

    std::string Signature() const
    {
        return std::string(name) + "(" + std::string(parameters) + ")";
    }
};

// Editor metadata is available without exposing Lua callbacks or creating a VM.
std::span<const BehaviorContextMethod> BehaviorContextMethods();
}
