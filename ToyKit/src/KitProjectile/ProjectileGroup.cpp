#include "KitProjectile/ProjectileGroup.h"
#include "KitProjectile/Projectile.h"
#include "Utils/Log.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace toy::kit {

GroupBehavior::GroupBehavior(OrbitDesc desc, float speed, ProjectileBehavior behavior)
    : mDesc(desc), mRates{}, mHeight(desc.startHeight), mBehavior(std::move(behavior))
{
    if (!std::isfinite(desc.startHeight) || !std::isfinite(desc.startDeg) || !(desc.arcDeg > 0 && desc.arcDeg <= 360) || desc.count < 1 || desc.count > MaxProjectileCount || !std::isfinite(desc.radius) || desc.radius <= 0 ||
        !std::isfinite(desc.orbitSec) || desc.orbitSec < 0 || !std::isfinite(desc.intervalSec) ||
        desc.intervalSec < 0 || !std::isfinite(speed) || speed < 0 || !std::isfinite(speed / desc.radius))
        throw std::invalid_argument("Invalid orbit");
    if (desc.orbitSec > 0 || mBehavior)
        mRates.angularDegPerSec = Math::ToDegrees(speed / desc.radius);
}

void GroupBehavior::Tick(float dt)
{
    if (!(dt > 0)) return;
    mTime += dt;
    if (mReleasedAt < 0 && !mBehavior && mTime >= mDesc.orbitSec)
        mReleasedAt = mDesc.orbitSec;
    if (mReleasedAt < 0 && mBehavior)
    {
        try
        {
            auto rates = mRates;
            const auto action = mBehavior({mTime, dt, false, &rates});
            if (action == "Release") mReleasedAt = mTime;
            else if (action != "Orbit") throw std::invalid_argument("Unknown group action: " + action);
            if (!std::isfinite(rates.angularDegPerSec) || !std::isfinite(rates.verticalPerSec))
                throw std::invalid_argument("Invalid orbit rates");
            mRates = rates;
        }
        catch (const std::exception& error)
        {
            toy::LogError("Group behavior: %s", error.what());
            mReleasedAt = mTime;
        }
    }
    mAngleDeg += mRates.angularDegPerSec * dt;
    mHeight += mRates.verticalPerSec * dt;
}

OrbitStep GroupBehavior::Slot(int index) const
{
    const int divisions = mDesc.arcDeg == 360 ? mDesc.count : std::max(1, mDesc.count - 1);
    const float angle = Math::ToRadians(mAngleDeg + mDesc.startDeg + mDesc.arcDeg * index / divisions);
    const float x = std::cos(angle), z = std::sin(angle);
    const bool release = mReleasedAt >= 0 && mTime >= mReleasedAt + mDesc.intervalSec * index;
    const Vector3 radial(x, 0, z);
    const Vector3 tangent = mRates.angularDegPerSec < 0 ? Vector3(z, 0, -x) : Vector3(-z, 0, x);
    return {radial * mDesc.radius + Vector3::UnitY * mHeight, release && mDesc.radial ? radial : tangent, release};
}

ProjectileGroup::ProjectileGroup(GroupBehavior behavior) : mBehavior(std::move(behavior)) {}

ProjectileGroup::~ProjectileGroup()
{
    for (auto& member : mMembers)
    {
        if (auto* body = static_cast<Projectile*>(member.handle.Resolve()))
        {
            body->mGrouped = false;
            body->mGroupStep.reset();
            body->mMotion->ContinueStraight();
        }
    }
}

void ProjectileGroup::Attach(int index, Projectile& body)
{
    if (index < 0 || index >= mBehavior.Count() || body.mGrouped || body.mGroupStep ||
        !body.mMotion || body.mMotion->IsCharging() || body.IsExpired() || body.HasHit() ||
        std::any_of(mMembers.begin(), mMembers.end(), [index](auto& m) { return m.index == index; }))
        throw std::invalid_argument("Invalid projectile group slot");
    mMembers.push_back({index, body.GetTargetHandle()});
    body.mGrouped = true;
    body.mMotion->SetDirection(mBehavior.Slot(index).tangent);
}

void ProjectileGroup::Update(float dt, const Vector3& center)
{
    if (Empty() || !(dt > 0)) return;
    mBehavior.Tick(dt);
    std::erase_if(mMembers, [&](const Member& member) {
        auto* body = static_cast<Projectile*>(member.handle.Resolve());
        if (!body) return true;
        if (!body->IsActive() || body->HasHit() || body->IsExpired())
        {
            body->mGrouped = false;
            body->mGroupStep.reset();
            return true;
        }
        const auto step = mBehavior.Slot(member.index);
        body->mMotion->SetDirection(step.tangent);
        body->mGroupStep = center + step.offset;
        body->mGrouped = !step.release;
        return step.release;
    });
}
} // namespace toy::kit
