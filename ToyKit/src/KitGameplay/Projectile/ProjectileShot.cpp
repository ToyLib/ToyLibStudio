#include "KitGameplay/Projectile/ProjectileShot.h"
#include "KitCharacter/Character.h"
#include "KitCore/Application/Audio.h"
#include "KitWorld/Particle/ParticleEffectDesc.h"

namespace toy::kit {

std::unique_ptr<Projectile> PlayProjectileImpact(Application& app, const ProjectileImpactDesc& hit,
                                                 const std::optional<ParticleEffectDesc>& particle,
                                                 Vector3 position, bool hurtbox)
{
    if (hurtbox && !hit.hitSE.empty())
    {
        const auto slash = hit.hitSE.find('/');
        PlaySE(&app, hit.hitSE.substr(0, slash), hit.hitSE.substr(slash + 1), {.volume = hit.volume});
    }
    if (hit.particle.empty())
    {
        return {};
    }
    if (!particle || particle->id != hit.particle)
    {
        throw std::invalid_argument("Impact particle ID mismatch");
    }
    ProjectileCreateInfo info;
    info.effect.particle = particle;
    info.lifeTime = hit.particleSec;
    auto effect = std::make_unique<Projectile>(&app, info);
    effect->SetPosition(position);
    effect->SetVisible(true);
    return effect;
}

ProjectileCreateInfo ProjectileShot::MakeCreateInfo(const ProjectileParticles& particles, const ProjectileDesc& flight,
                                                     const Character& shooter, const IntParameters& overrides)
{
    auto info = MakeProjectileCreateInfo(flight, particles.flight);
    info.impactParticle = particles.impact;
    const auto hit = flight.impact.value_or(ProjectileImpactDesc{});
    info.colliderHalfSize = hit.colliderHalfSize;
    const auto* body = shooter.GetBodyCollider();
    const auto team = body ? body->GetFlags() & (C_PLAYER_TEAM | C_ENEMY_TEAM) : 0u;
    if (team != C_PLAYER_TEAM && team != C_ENEMY_TEAM)
    {
        throw std::invalid_argument("ProjectileShot requires one shooter team");
    }
    info.colliderFlags = team | C_HITBOX;
    if (hit.inheritKnockback)
    {
        info.knockback = shooter.GetAttackKnockback();
    }
    else
    {
        info.knockback.enabled = false;
    }
    info.hitParameters = overrides;
    if (!overrides.GetInt("damage"))
    {
        info.hitParameters.SetInt("damage", hit.damage);
    }
    return info;
}

ProjectileShot::ProjectileShot(Application* owner, Vector3 position, Vector3 direction, const ColliderComponent* target,
                               const Character& shooter, const ProjectileAsset& flight, const ProjectileCreateInfo& info)
    : app(*owner), body(owner, info), impact(flight.desc.impact.value_or(ProjectileImpactDesc{})),
      impactParticle(info.impactParticle)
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
        if (remaining <= 0)
        {
            body.SetVisible(false);
        }
        if (effect && effect->IsExpired())
        {
            effect.reset();
        }
        return false;
    }
    if (!body.HasHit())
    {
        body.UpdateMotion(dt, lockedTarget);
        return false;
    }
    impacted = true;
    remaining = impact.lingerSec;
    if (remaining <= 0)
    {
        body.SetVisible(false);
    }
    effect = PlayProjectileImpact(app, impact, impactParticle, body.GetPosition(), body.HasHitHurtbox());
    return body.HasHitHurtbox();
}

bool ProjectileShot::IsFinished() const
{
    return impacted ? remaining <= 0 && !effect : !body.HasHit() && body.IsExpired();
}

} // namespace toy::kit
