#include "KitGameplay/Projectile/Projectile.h"

#include "Engine/Core/Application.h"
#include "Physics/BoundingVolumeComponent.h"
#include "Physics/ColliderComponent.h"

namespace toy::kit {

//-----------------------------------------------------------------------------
Projectile::Projectile(toy::Application* app, const ProjectileCreateInfo& desc)
    : Prefab(app)
    , mLifeTime(desc.lifeTime)
{
    mEffect = AttachEffect(*GetActor(), desc.effect, false);

    if (desc.colliderHalfSize > 0.0f)
    {
        const float h = desc.colliderHalfSize;
        mHitbox = GetActor()->CreateComponent<toy::ColliderComponent>();
        mHitbox->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-h, -h, -h), Vector3(h, h, h));
        mHitbox->SetFlags(desc.colliderFlags);
        mHitbox->SetHitParameters(desc.hitParameters);
        mHitbox->SetKnockback(desc.knockback);
        mHitbox->SetIsTrigger(true); // 敵や壁を押し出さない
        mHitbox->SetEnabled(false);

        TrackCollider(mHitbox);
        OnCollision().Connect([this](const CollisionEvent& e) { HandleCollision(e); });
    }
}

void Projectile::StartMotion(Vector3 direction, ProjectileMotionDesc desc, const ColliderComponent* target,
                             ProjectileBehavior behavior)
{
    if (HasHit() || IsExpired() || mGrouped || mGroupStep)
    {
        return;
    }
    if (!mMove)
    {
        mMove = GetActor()->CreateComponent<toy::AgentMoveComponent>();
    }
    mMotion.emplace(direction, desc, target);
    mMotion->SetBehavior(std::move(behavior));
    SetCollisionEnabled(!mMotion->IsCharging());
}

void Projectile::UpdateMotion(float dt, const ColliderComponent* lockedTarget)
{
    if (!mMotion || HasHit() || IsExpired())
    {
        return;
    }
    if (!(dt > 0))
    {
        return;
    }
    // 離脱フレームも最後のグループ指示だけを適用する。
    if (mGroupStep)
    {
        mMove->MoveBy(*mGroupStep - GetPosition());
        mGroupStep.reset();
        return;
    }
    if (mGrouped)
    {
        return;
    }
    const bool charging = mMotion->IsCharging();
    const auto displacement = mMotion->StepDisplacement(GetPosition(), dt, lockedTarget);
    if (!charging)
    {
        const auto start = GetPosition();
        mMove->MoveBy(displacement);
        // 一フレームで細い尾根を越えても、弾の中心が最初に地表に触れた位置で止める。
        Vector3 point;
        if (mHitbox && mCollisionRequested &&
            GetApp()->GetPhysWorld()->Terrain().CastSegment(start, GetPosition(), point))
        {
            SetPosition(point);
            mHit = true;
            SetCollisionEnabled(false);
        }
    }
    else if (!mMotion->IsCharging())
    {
        SetCollisionEnabled(true);
    }
}

//=============================================================================
// 表示と衝突判定の切り替え
//=============================================================================
void Projectile::SetVisible(bool visible)
{
    mEffect.SetVisible(visible);
}

void Projectile::SetCollisionEnabled(bool enabled)
{
    // 無効化は即時に反映し、有効化は次の OnUpdate まで保留する。
    mCollisionRequested = enabled;
    if (mHitbox && !enabled)
    {
        mHitbox->SetEnabled(false);
    }
}

// 相手チームの被弾判定、またはチームに属さない壁への最初の命中だけを記録する。
void Projectile::HandleCollision(const CollisionEvent& event)
{
    toy::ColliderComponent* other = event.other;
    if (mHit || !mCollisionRequested || !other)
    {
        return;
    }

    const uint32_t teams = toy::C_PLAYER_TEAM | toy::C_ENEMY_TEAM;
    const uint32_t selfTeam  = mHitbox->GetFlags() & teams;
    const uint32_t otherTeam = other->GetFlags() & teams;

    bool hurtbox = false;
    if (other->HasFlag(toy::C_HURTBOX) && otherTeam != 0 && otherTeam != selfTeam)
    {
        auto* target = FromActor(other->GetOwner());
        if (target && (!target->IsActive() || target->IsDefeated()))
        {
            return;
        }
        hurtbox = true;
    }
    else if (!other->HasFlag(toy::C_WALL) || otherTeam != 0)
    {
        return; // キャラ本体に C_WALL が付いていても壁扱いしない
    }

    mHit = true;
    mHitHurtbox = hurtbox;
    SetCollisionEnabled(false);
    // 通知先で別の接触が発生しても、同じ弾を二度適用しない。
    if (hurtbox && mHitbox->HasFlag(toy::C_HITBOX))
    {
        DeliverHit(*other, *mHitbox);
    }
}

//=============================================================================
// 毎フレーム処理
//=============================================================================
void Projectile::OnUpdate(float deltaTime)
{
    mElapsed += deltaTime;
    if (mMotion && IsExpired())
    {
        SetCollisionEnabled(false);
    }
    if (mHitbox && mCollisionRequested)
    {
        mHitbox->SetEnabled(true);
    }
}

} // namespace toy::kit
