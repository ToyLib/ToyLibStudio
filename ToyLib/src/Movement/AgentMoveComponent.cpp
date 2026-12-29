#include "Movement/AgentMoveComponent.h"
#include "Engine/Core/Actor.h"
#include "Physics/GravityComponent.h"
#include <algorithm>
#include <cmath>

namespace toy {

void AgentMoveComponent::MoveBy(const Vector3& displacement)
{
    if (IsTickEnabled() && GetIsMovable())
    {
        auto& actor = *GetOwner();
        actor.SetPosition(GravityComponent::LimitTerrainMove(actor, actor.GetPosition() + displacement));
    }
}

void AgentMoveComponent::Move(const Vector3& velocity, float dt)
{
    if (dt > 0.f)
    {
        MoveBy(velocity * dt);
    }
}

void AgentMoveComponent::TurnTo(const Quaternion& rotation, float degreesPerSecond)
{
    const float lengthSq = rotation.LengthSq();
    if (!IsTickEnabled() || !GetIsTurnable() || !std::isfinite(degreesPerSecond)
        || !std::isfinite(lengthSq) || lengthSq <= Math::NearZeroEpsilon)
    {
        return;
    }
    const auto target = Quaternion::Normalize(rotation);
    if (degreesPerSecond <= 0.f)
    {
        StopTurning();
        GetOwner()->SetRotation(target);
        return;
    }
    mTarget = target;
    mRadiansPerSecond = Math::ToRadians(degreesPerSecond);
}

void AgentMoveComponent::OnUpdate(float dt)
{
    if (!mTarget || !GetIsTurnable() || !(dt > 0.f))
    {
        return;
    }
    const auto& current = GetOwner()->GetRotation();
    // q と -q は同じ姿勢。Slerp が選ぶ短い弧に沿って残りの角度を求める。
    const float cosine = std::min(1.f, std::abs(Quaternion::Dot(current, *mTarget)));
    const float angle = 2.f * std::acos(cosine);
    const float step = mRadiansPerSecond * dt;
    if (step >= angle)
    {
        GetOwner()->SetRotation(*mTarget);
        StopTurning();
        return;
    }
    GetOwner()->SetRotation(Quaternion::Slerp(current, *mTarget, step / angle));
}

} // namespace toy
