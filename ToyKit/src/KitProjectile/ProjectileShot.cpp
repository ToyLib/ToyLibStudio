#include "KitProjectile/ProjectileShot.h"
#include "KitCharacter/Character.h"
#include "KitCore/Audio.h"
#include "KitParticle/ParticleDefinition.h"

namespace toy::kit {

std::unique_ptr<Projectile> PlayProjectileImpact(Application& app, const ProjectileImpactDesc& hit,
                                                 Vector3 position, bool hurtbox)
{
    if (hurtbox && !hit.hitSE.empty())
    {
        const auto slash = hit.hitSE.find('/');
        PlaySE(&app, hit.hitSE.substr(0, slash), hit.hitSE.substr(slash + 1), {.volume = hit.volume});
    }
    if (hit.particle.empty()) return {};
    auto particle = LoadParticle(app, hit.particle);
    if (particle.id.empty()) return {};
    ProjectileCreateInfo info;
    info.effect.particle = std::move(particle);
    info.lifeTime = hit.particleSec;
    auto effect = std::make_unique<Projectile>(&app, info);
    effect->SetPosition(position);
    effect->SetVisible(true);
    return effect;
}

ProjectileCreateInfo ProjectileShot::MakeCreateInfo(Application& app, const ProjectileDesc& flight,
                                                     const Character& shooter, const IntParameters& overrides)
{
    auto info = MakeProjectileCreateInfo(app, flight);
    const auto hit = flight.impact.value_or(ProjectileImpactDesc{});
    info.colliderHalfSize = hit.colliderHalfSize;
    info.colliderFlags = C_PLAYER_TEAM | C_HITBOX;
    if (hit.inheritKnockback) info.knockback = shooter.GetAttackKnockback();
    else info.knockback.enabled = false;
    info.hitParameters = overrides;
    if (!overrides.GetInt("damage")) info.hitParameters.SetInt("damage", hit.damage);
    return info;
}

ProjectileShot::ProjectileShot(Application* owner, Vector3 position, Vector3 direction, const ColliderComponent* target,
                               const Character& shooter, const ProjectileAsset& flight, const ProjectileCreateInfo& info)
    : app(*owner), body(owner, info), impact(flight.desc.impact.value_or(ProjectileImpactDesc{}))
{
    body.SetShooter(shooter);
    body.SetPosition(position);
    body.SetVisible(true);
    body.StartMotion(direction, flight.desc.motion, target, MakeProjectileBehavior(flight));
}

bool ProjectileShot::Update(float dt, const ColliderComponent* lockedTarget)
{
    if (impacted)
    {
        remaining -= dt;
        if (remaining <= 0) body.SetVisible(false);
        if (effect && effect->IsExpired()) effect.reset();
        return false;
    }
    if (!body.HasHit())
    {
        body.UpdateMotion(dt, lockedTarget);
        return false;
    }
    impacted = true;
    remaining = impact.lingerSec;
    if (remaining <= 0) body.SetVisible(false);
    effect = PlayProjectileImpact(app, impact, body.GetPosition(), body.HasHitHurtbox());
    return body.HasHitHurtbox();
}

bool ProjectileShot::IsFinished() const
{
    return impacted ? remaining <= 0 && !effect : !body.HasHit() && body.IsExpired();
}

} // namespace toy::kit
