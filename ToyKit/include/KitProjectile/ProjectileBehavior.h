#pragma once

#include <functional>
#include <string>

namespace toy::kit {

// 角速度は度/秒、上下速度はワールド単位/秒。
struct OrbitRates
{
    float angularDegPerSec;
    float verticalPerSec;
};

// 溜めとグループ制御中は個別の時計を進めない。
struct FlightContext
{
    float elapsed;
    float dt;
    bool hasTarget;
    // グループだけが更新できる周回速度。変更はその更新から離脱まで維持する。
    OrbitRates* orbit = nullptr;
};

// 戻り値は 1 更新分の Action ID。C++ と Lua は同じ実行処理を使う。
using ProjectileBehavior = std::function<std::string(const FlightContext&)>;
struct ProjectileAsset;
ProjectileBehavior MakeProjectileBehavior(const ProjectileAsset& asset);
ProjectileBehavior LuaProjectileBehavior(const std::string& source);
} // namespace toy::kit
