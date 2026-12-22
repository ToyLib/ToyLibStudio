#include "CameraCollision.h"
#include "Camera/CameraManager.h"
#include "Camera/CameraFloorComponent.h"
#include "Camera/TrackingCameraComponent.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Physics/PhysWorld.h"
#include <algorithm>
#include <cmath>

namespace toy {

static constexpr float GroundClearance = 0.10f;

CameraFloorComponent::CameraFloorComponent(Actor* owner, float size)
    : Component(owner), mHalfSize(size * 0.5f)
{
    if (auto* app = owner->GetApp())
    {
        app->GetCameraManager()->mCameraFloors.push_back(this);
    }
}

CameraFloorComponent::~CameraFloorComponent()
{
    if (auto* app = GetOwner()->GetApp())
    {
        std::erase(app->GetCameraManager()->mCameraFloors, this);
    }
}

void CameraFloorComponent::Apply(Vector3& eye) const
{
    const auto center = GetOwner()->GetWorldTransform().GetTranslation();
    if (std::abs(eye.x - center.x) <= mHalfSize && std::abs(eye.z - center.z) <= mHalfSize)
    {
        eye.y = std::max(eye.y, center.y + GroundClearance);
    }
}

void TrackingCameraComponent::ApplyCameraFloor(Vector3& eye, const Vector3& target) const
{
    if (auto* app = GetOwner()->GetApp())
    {
        app->GetCameraManager()->ApplyCameraFloor(eye, target);
    }
}

namespace camera {

std::optional<WallHit> FindWall(const Actor& owner, const Vector3& origin, const Vector3& cameraPos,
                                float padding)
{
    const auto* world = owner.GetApp() ? owner.GetApp()->GetPhysWorld() : nullptr;
    if (!world)
    {
        return {};
    }

    Vector3 direction = cameraPos - origin;
    const float length = direction.Length();
    if (length <= Math::NearZeroEpsilon)
    {
        return {};
    }
    direction *= 1.0f / length;

    RaycastHit hit;
    if (!world->Queries().Raycast(origin, direction, length + padding, {.anyOf = C_WALL}, hit))
    {
        return {};
    }
    // 始点付近の誤検出と床・天井に近い面を除外する。
    if (!(hit.distance >= std::max(0.05f, Radius * 0.25f) && hit.distance <= length + padding))
    {
        return {};
    }
    if (std::fabs(hit.normal.y) > 0.35f)
    {
        return {};
    }
    return WallHit{direction, length, hit.distance};
}

// 注視点に寄せても地面に近すぎる場合にだけ高さを補正する。
void ResolveGround(const Actor& owner, Vector3& cameraPos, const Vector3& target, float alpha)
{
    const auto* world = owner.GetApp() ? owner.GetApp()->GetPhysWorld() : nullptr;
    if (!world)
    {
        return;
    }
    const Vector3 origin = cameraPos + Vector3::UnitY * 0.05f;
    GroundHit hit;
    if (!world->Ground().RayDown(origin, 50.0f, {.anyOf = C_GROUND}, hit) || !hit.hit)
    {
        return;
    }
    if (hit.y > cameraPos.y + 0.10f)
    {
        return;
    }
    const float minY = hit.y + GroundClearance;
    if (cameraPos.y >= minY)
    {
        return;
    }

    // 注視方向に沿って移動できる分だけカメラを寄せ、足りない高さを最後に補間する。
    Vector3 toward = target - cameraPos;
    const float distance = toward.Length();
    if (distance > Math::NearZeroEpsilon)
    {
        toward *= 1.0f / distance;
        if (toward.y > 1e-6f)
        {
            const float slide = (minY - cameraPos.y) / toward.y;
            cameraPos += toward * std::min(slide, std::max(0.0f, distance - 0.05f));
        }
    }
    if (cameraPos.y < minY)
    {
        cameraPos.y += (minY - cameraPos.y) * alpha;
    }
}

} // namespace camera
} // namespace toy
