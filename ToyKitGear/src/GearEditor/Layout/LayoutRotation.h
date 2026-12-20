#pragma once

#include "Utils/JsonHelper.h"
#include "Utils/MathUtil.h"
#include <imgui.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace toy::kit::gear {

inline Quaternion LayoutRotation(const nlohmann::json& entry)
{
    if (!entry.contains("rotation"))
    {
        return Quaternion::Identity;
    }
    const auto& q = entry.at("rotation");
    return Quaternion(q.at(0), q.at(1), q.at(2), q.at(3));
}

// Quaternion::FromEulerDegrees の逆変換。Y が ±90 度の場合は Z を 0 に固定する。
inline std::array<float, 3> LayoutAngles(Quaternion q)
{
    if (q.LengthSq() == 0)
    {
        return {};
    }
    q.Normalize();
    const float sine = 2 * (q.x*q.z + q.y*q.w);
    const float a = 2 * (q.x*q.w - q.y*q.z);
    const float b = 1 - 2 * (q.x*q.x + q.y*q.y);
    const float cosine = std::hypot(a, b);
    if (cosine < 1.e-6f)
    {
        return {Math::ToDegrees(2 * std::atan2(q.x, q.w)), std::copysign(90.f, sine), 0};
    }
    if (q.x == 0 && q.z == 0)
    {
        return {0, Math::ToDegrees(2 * std::atan2(q.y, q.w)), 0};
    }
    return {Math::ToDegrees(std::atan2(a, b)), Math::ToDegrees(std::atan2(sine, cosine)),
            Math::ToDegrees(std::atan2(2 * (q.z*q.w - q.x*q.y), 1 - 2 * (q.y*q.y + q.z*q.z)))};
}

inline bool EditLayoutRotation(nlohmann::json& entry)
{
    auto angles = LayoutAngles(LayoutRotation(entry));
    if (!ImGui::DragFloat3("Rotation (deg)", angles.data(), .5f))
    {
        return false;
    }
    const auto q = Quaternion::FromEulerDegrees(Vector3(angles[0], angles[1], angles[2]));
    entry["rotation"] = {q.x, q.y, q.z, q.w};
    return true;
}

} // namespace toy::kit::gear
