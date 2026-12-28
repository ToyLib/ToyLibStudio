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

// 編集用のメタデータは Lua コールバックの公開や VM の生成なしで取得できる。
std::span<const BehaviorContextMethod> BehaviorContextMethods();
}
