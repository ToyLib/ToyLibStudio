#pragma once

#include <functional>
#include <string>

namespace toy::kit {

// 飛行開始からの時間。溜めとグループ制御中は個別の時計を進めない。
struct FlightContext
{
    float elapsed;
    float dt;
    bool hasTarget;
};

// 戻り値は 1 更新分の Action ID。C++ と Lua は同じ実行処理を使う。
using ProjectileBehavior = std::function<std::string(const FlightContext&)>;
struct ProjectileAsset;
ProjectileBehavior MakeProjectileBehavior(const ProjectileAsset& asset);
ProjectileBehavior LuaProjectileBehavior(const std::string& source);
} // namespace toy::kit
