#include "KitProjectile/Projectile.h"

#include "Engine/Core/Application.h"
#include "Asset/AssetManager.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Physics/BoundingVolumeComponent.h"
#include "Physics/ColliderComponent.h"

namespace toy::kit {

//-----------------------------------------------------------------------------
Projectile::Projectile(toy::Application* app, const ProjectileDesc& desc)
    : Prefab(app)
    , mLightColor(desc.lightColor)
    , mLifeTime(desc.lifeTime)
{
    mParticle = GetActor()->CreateComponent<toy::ParticleComponent>();
    if (!desc.particleTexture.empty())
    {
        const auto [textureMount, textureRelative] = GetApp()->GetAssetManager()->SplitPath(desc.particleTexture);
        mParticle->SetTexture(GetApp()->GetAssetManager()->GetTexture(textureMount, textureRelative));
    }
    if (desc.particle)
    {
        mParticle->Configure(*desc.particle);
    }

    mLight = GetActor()->CreateComponent<toy::PointLightComponent>();
    mLight->SetColor(mLightColor);
    mLight->SetEnabled(false);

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

void Projectile::StartMotion(Vector3 direction, ProjectileMotionDesc desc, const ColliderComponent* target)
{
    if (HasHit() || IsExpired())
    {
        return;
    }
    mMotion.emplace(direction, desc, target);
    SetCollisionEnabled(!mMotion->IsCharging());
}

void Projectile::UpdateMotion(float dt, const ColliderComponent* lockedTarget)
{
    if (!mMotion || HasHit() || IsExpired())
    {
        return;
    }
    const bool charging = mMotion->IsCharging();
    const auto next = mMotion->Advance(GetPosition(), dt, lockedTarget);
    if (!charging)
    {
        SetPosition(next);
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
    if (visible)
    {
        mParticle->Play();
        mLight->SetEnabled(true);
        mLight->SetColor(mLightColor);
    }
    else
    {
        mParticle->Clear();
        mLight->SetEnabled(false);
    }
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

    bool character = false;
    if (other->HasFlag(toy::C_HURTBOX) && otherTeam != 0 && otherTeam != selfTeam)
    {
        const auto* target = FromActor(other->GetOwner());
        if (target && (!target->IsActive() || target->IsDefeated()))
        {
            return;
        }
        character = true;
    }
    else if (!other->HasFlag(toy::C_WALL) || otherTeam != 0)
    {
        return; // キャラ本体に C_WALL が付いていても壁扱いしない
    }

    mHit = true;
    mHitCharacter = character;
    SetCollisionEnabled(false);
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
