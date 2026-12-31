#pragma once

#include "Utils/MathUtil.h"
#include <cmath>
#include <span>
#include <string_view>

namespace toy::kit
{
// 景観のローカル座標で指定する。幅・奥行きは中心から端までの距離。
struct FootstepArea
{
    std::string_view surface;
    float x{};
    float z{};
    float halfWidth{};
    float halfDepth{};
    bool ellipse{};

    bool Contains(const Vector3& point) const
    {
        if (halfWidth <= 0.f || halfDepth <= 0.f)
        {
            return false;
        }
        const float dx = std::abs(point.x - x);
        const float dz = std::abs(point.z - z);
        if (dx > halfWidth || dz > halfDepth)
        {
            return false;
        }
        const float u = dx / halfWidth;
        const float v = dz / halfDepth;
        return !ellipse || u * u + v * v <= 1.f;
    }
};

inline std::string_view FootstepSurfaceAt(std::span<const FootstepArea> areas, const Vector3& point,
                                          std::string_view fallback)
{
    for (const auto& area : areas)
    {
        if (area.Contains(point))
        {
            return area.surface;
        }
    }
    return fallback;
}

struct FootstepSounds
{
    std::string_view surface;
    std::string_view left;
    std::string_view right;
};

inline std::string_view SelectFootstep(std::span<const FootstepSounds> sounds, std::string_view surface,
                                       int foot, std::string_view fallback)
{
    for (const auto& pair : sounds)
    {
        if (pair.surface == surface)
        {
            const auto file = foot == 0 ? pair.left : pair.right;
            return file.empty() ? fallback : file;
        }
    }
    return fallback;
}
}
