#pragma once

#include "KitPrefab/TargetHandle.h"
#include "KitProjectile/ProjectileBehavior.h"
#include "Utils/MathUtil.h"
#include <vector>

namespace toy::kit {
class Projectile;

struct OrbitDesc
{
    int count = 8;
    float radius = 2;
    float orbitSec = 1;
    float intervalSec = 0;
    float startDeg = 0;
    float arcDeg = 360;
    bool radial = false;
};

struct OrbitStep
{
    Vector3 offset;
    Vector3 tangent;
    bool release;
};

// 全弾で一つの時計。Orbit と Release を一群につき 1 更新 1 回だけ選ぶ。
class GroupBehavior
{
public:
    GroupBehavior(OrbitDesc desc, float speed, ProjectileBehavior behavior = {});
    void Tick(float dt);
    OrbitStep Slot(int index) const;
    int Count() const { return mDesc.count; }

private:
    OrbitDesc mDesc;
    float mSpeed;
    ProjectileBehavior mBehavior;
    float mTime = 0;
    float mReleasedAt = -1;
};

// Update の後で各弾の UpdateMotion を一度呼ぶ。弾の所有権は生成側に残す。
class ProjectileGroup
{
public:
    explicit ProjectileGroup(GroupBehavior behavior);
    ~ProjectileGroup();
    ProjectileGroup(const ProjectileGroup&) = delete;
    ProjectileGroup& operator=(const ProjectileGroup&) = delete;
    void Attach(int index, Projectile& body);
    void Update(float dt, const Vector3& center);
    bool Empty() const { return mMembers.empty(); }

private:
    struct Member { int index; TargetHandle handle; };
    GroupBehavior mBehavior;
    std::vector<Member> mMembers;
};
} // namespace toy::kit
