#pragma once
#include "KitCharacter/Character.h"

namespace toy::kit::runtime {

// 斜面での高低差を1フレームの昇降量に収め、補正待ちの停止を防ぐ。
inline float FlightSpeed(const Character& body, const FlightDesc& flight, const Vector3& direction, float speed)
{
    const auto* gravity = body.Gravity();
    if (!gravity || !gravity->HasGroundPose())
    {
        return speed;
    }
    const auto normal = gravity->GetGroundNormal();
    const float rise = -Vector3::Dot(normal, direction);
    if (std::abs(rise) <= .001f || normal.y <= 0.f)
    {
        return speed;
    }
    const float vertical = rise > 0 ? flight.riseSpeed : flight.fallSpeed;
    // サブステップの端数や足位置の変化を吸収する余裕を残す。
    constexpr float kTrackingRatio = .95f;
    return std::min(speed, kTrackingRatio * vertical * normal.y / std::abs(rise));
}

} // namespace toy::kit::runtime
