#include "Graphics/Light/SpotLightComponent.h"
#include "Engine/Core/Actor.h"
#include "Render/LightingManager.h"

#include <algorithm>
#include <cmath>

namespace toy {

void SpotLightComponent::SetConeAngles(float innerDegrees, float outerDegrees)
{
    mOuterDegrees = std::clamp(outerDegrees, 0.0f, 90.0f);
    mInnerDegrees = std::clamp(innerDegrees, 0.0f, mOuterDegrees);
}

Vector3 SpotLightComponent::GetDirection() const
{
    return Vector3::Normalize(Vector3::Transform(mLocalDirection, GetOwner()->GetWorldTransform(), 0.f));
}

void SpotLightComponent::ApplyCone(PointLightData& light) const
{
    light.direction = GetDirection();
    light.innerCos = std::cos(Math::ToRadians(mInnerDegrees));
    light.outerCos = std::max(0.0f, std::cos(Math::ToRadians(mOuterDegrees)));
}

} // namespace toy
