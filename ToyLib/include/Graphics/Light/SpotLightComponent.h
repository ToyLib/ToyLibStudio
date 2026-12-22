#pragma once

#include "Graphics/Light/PointLightComponent.h"

namespace toy {

// Actor のワールド座標からローカル +Z 方向に照射する。点光源と登録枠を共有。
class SpotLightComponent : public PointLightComponent
{
public:
    using PointLightComponent::PointLightComponent;

    // 中心軸からの半角（度）。内側は全輝度、外側まで滑らかに減衰する。
    void SetConeAngles(float innerDegrees, float outerDegrees);
    void SetCastShadow(bool enabled) { mCastShadow = enabled; }
    bool GetCastShadow() const { return mCastShadow; }
    float GetInnerAngle() const { return mInnerDegrees; }
    float GetOuterAngle() const { return mOuterDegrees; }
    void SetLocalDirection(const Vector3& direction)
    {
        mLocalDirection = direction.LengthSq() > 0 ? Vector3::Normalize(direction) : Vector3::UnitZ;
    }
    Vector3 GetDirection() const;
    void ApplyCone(PointLightData& light) const override;

private:
    bool mCastShadow { false };
    Vector3 mLocalDirection { Vector3::UnitZ };
    float mInnerDegrees { 20.0f };
    float mOuterDegrees { 30.0f };
};

} // namespace toy
