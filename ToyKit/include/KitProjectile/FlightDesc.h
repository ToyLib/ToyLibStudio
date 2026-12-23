#pragma once
#include "KitProjectile/ProjectileGroup.h"
#include "KitProjectile/ProjectileMotion.h"
#include <filesystem>
#include <optional>

namespace toy::kit {

// 飛行の設定は見た目や陣営から独立し、同じ粒子で複数の軌道を使える。
struct FlightDesc
{
    std::string particle;
    ProjectileMotionDesc motion{25, .3f, 3};
    float flightSec = 1.5f;
    std::optional<OrbitDesc> orbit;
    std::string individualLua, groupLua;

    ProjectileBehavior Individual() const;
    GroupBehavior Group() const;
};

std::string FlightJson(const FlightDesc& desc);
FlightDesc ReadFlight(const std::filesystem::path& file);
void SaveFlight(const std::filesystem::path& file, const FlightDesc& desc, const std::string& original);
}
