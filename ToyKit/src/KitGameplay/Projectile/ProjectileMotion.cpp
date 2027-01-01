#include "KitGameplay/Projectile/ProjectileMotion.h"
#include "KitWorld/Prefab/Prefab.h"
#include "Physics/ColliderComponent.h"
#include <algorithm>
#include <stdexcept>
#include "Utils/Log.h"

namespace toy::kit {

ProjectileMotion::ProjectileMotion(Vector3 direction, ProjectileMotionDesc desc, const ColliderComponent* target)
    : mDirection(direction)
    , mSpeed(std::max(0.f, desc.speed))
    , mChargeRemaining(desc.chargeSec)
    , mHomingRate(desc.homingRate)
    , mTargetId(Prefab::TargetId(target))
{
    if (mDirection.LengthSq() > Math::NearZeroEpsilon)
    {
        mDirection.Normalize();
    }
    else
    {
        mDirection = Vector3::Zero;
    }
}

Vector3 ProjectileMotion::Advance(const Vector3& position, float dt, const ColliderComponent* lockedTarget)
{
    return position + StepDisplacement(position, dt, lockedTarget);
}

Vector3 ProjectileMotion::StepDisplacement(const Vector3& position, float dt, const ColliderComponent* lockedTarget)
{
    if (dt <= 0.f)
    {
        return Vector3::Zero;
    }
    // 生成時の対象とロック先が異なる間は、直前の進行方向を保つ。
    const bool locked = mTargetId && Prefab::TargetId(lockedTarget) == mTargetId;
    bool home = locked && mHomingRate > 0.f;
    if (mBehavior && !IsCharging())
    {
        try
        {
            const auto action = mBehavior({mElapsed, dt, locked});
            mElapsed += dt;
            if (action == "Stop")
            {
                return Vector3::Zero;
            }
            if (action == "Straight")
            {
                home = false;
            }
            else if (action != "Home")
            {
                throw std::invalid_argument("Unknown flight action: " + action);
            }
        }
        catch (const std::exception& error)
        {
            toy::LogError("Projectile behavior: %s", error.what());
            mBehavior = {};
            mHomingRate = 0;
            home = false;
        }
    }
    if (home)
    {
        Vector3 desired = lockedTarget->GetCenterPosition() - position;
        if (desired.LengthSq() > Math::NearZeroEpsilon)
        {
            desired.Normalize();
            // 発射待ちの間は直接目標を向き、発射後は経過時間に応じて少しずつ向きを変える。
            const float t = IsCharging() ? 1.f : std::min(1.f, mHomingRate * dt);
            Vector3 direction = mDirection * (1.f - t) + desired * t;
            if (direction.LengthSq() > Math::NearZeroEpsilon)
            {
                direction.Normalize();
                mDirection = direction;
            }
        }
    }
    // 待ち時間が終わるフレームは発射位置で衝突判定を開始し、次の更新から移動する。
    if (IsCharging())
    {
        mChargeRemaining -= dt;
        return Vector3::Zero;
    }
    return mDirection * (mSpeed * dt);
}

} // namespace toy::kit
