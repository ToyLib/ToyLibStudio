#pragma once
#include "KitGameplay/Projectile/ProjectileDesc.h"

#include "KitWorld/Prefab/TargetHandle.h"
#include "KitGameplay/Projectile/ProjectileBehavior.h"
#include "Utils/MathUtil.h"
#include <vector>

namespace toy::kit {
class Projectile;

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
    OrbitRates mRates;
    float mAngleDeg{};
    float mHeight;
    ProjectileBehavior mBehavior;
    float mTime{};
    float mReleasedAt{-1};
};

GroupBehavior MakeGroupBehavior(const ProjectileAsset& asset);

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
