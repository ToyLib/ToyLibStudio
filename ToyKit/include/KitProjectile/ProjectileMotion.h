#pragma once

#include "Utils/MathUtil.h"
#include <cstdint>
#include "KitProjectile/ProjectileBehavior.h"

namespace toy { class ColliderComponent; }

namespace toy::kit {

struct ProjectileMotionDesc
{
    float speed = 0.f;
    float chargeSec = 0.f;
    float homingRate = 0.f; // 0 で直進。正なら発射前は対象を向き、発射後は徐々に旋回する。
};

// 初期対象の個体 ID だけを保持する。ロック解除・対象変更中は直前の向きに直進する。
class ProjectileMotion
{
public:
    ProjectileMotion(Vector3 direction, ProjectileMotionDesc desc, const ColliderComponent* target = nullptr);
    void SetBehavior(ProjectileBehavior behavior)
    {
        mBehavior = std::move(behavior);
        mElapsed = 0;
    }
    void SetDirection(Vector3 direction) { mDirection = direction; }
    void ContinueStraight() { mBehavior = {}; mHomingRate = 0; }
    bool IsCharging() const { return mChargeRemaining > 0.f; }
    // 1 回の更新で適用するワールド変位。溜めが終了する更新もゼロ。
    Vector3 StepDisplacement(const Vector3& position, float dt, const ColliderComponent* lockedTarget = nullptr);
    Vector3 Advance(const Vector3& position, float dt, const ColliderComponent* lockedTarget = nullptr);

private:
    ProjectileBehavior mBehavior;
    float mElapsed = 0;
    Vector3 mDirection;
    float mSpeed;
    float mChargeRemaining;
    float mHomingRate;
    uint64_t mTargetId;
};

} // namespace toy::kit
