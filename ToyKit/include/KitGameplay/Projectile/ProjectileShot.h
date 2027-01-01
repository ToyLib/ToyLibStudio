#pragma once
#include "KitGameplay/Projectile/ProjectileAsset.h"
#include "KitGameplay/Projectile/Projectile.h"

namespace toy::kit {
class Character;

// プレビューとゲームで共通の着弾演出。壁に当たったときは命中音を鳴らさない。
std::unique_ptr<Projectile> PlayProjectileImpact(Application& app, const ProjectileImpactDesc& impact,
                                                 const std::optional<ParticleEffectDesc>& particle,
                                                 Vector3 position, bool hurtbox);

// 射手の陣営を引き継ぐ攻撃弾。飛行中は Projectile が衝突を検出し、命中後は本体と着弾演出を別々に回収する。
class ProjectileShot
{
public:
    static ProjectileCreateInfo MakeCreateInfo(const ProjectileParticles& particles, const ProjectileDesc& flight,
                                               const Character& shooter, const IntParameters& overrides);
    ProjectileShot(Application* app, Vector3 position, Vector3 direction, const ColliderComponent* target,
                   const Character& shooter, const ProjectileAsset& flight, const ProjectileCreateInfo& info);
    void OverrideSound(const std::string& path, float volume)
    {
        impact.hitSE = path;
        impact.volume = volume;
    }
    Projectile& Body() { return body; }
    bool Update(float dt, const ColliderComponent* lockedTarget);
    bool IsFinished() const;
    const Projectile* ImpactEffect() const { return effect.get(); }

private:
    Application& app;
    Projectile body;
    ProjectileImpactDesc impact;
    std::optional<ParticleEffectDesc> impactParticle;
    std::unique_ptr<Projectile> effect;
    bool impacted{};
    float remaining{};
};
} // namespace toy::kit
