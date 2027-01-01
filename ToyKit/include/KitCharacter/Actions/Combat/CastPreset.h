#pragma once
#include "KitCharacter/Module/CharacterRegistry.h"
#include "KitGameplay/Projectile/ProjectileShots.h"

namespace toy::kit::runtime {

// 発射の瞬間だけ有効。弾と命中時の処理は術者の Resident が保持する。
struct CastWave
{
    Application* app{};
    Character& body;
    Vector3 origin{}, aim{};
    int index{};
    ProjectileShots<>& shots;
    const ProjectileAsset& asset;
    const ProjectileParticles& particles;
};

enum class CastPhase
{
    Charging,
    Firing,
    Recovery
};

struct CastProgress
{
    CastPhase phase{CastPhase::Charging};
    Vector3 origin{}, aim{};
    int emitted{}, waves{};
    float time{}, next{};
    bool normalized{};
};

std::optional<CastProgress> InspectCast(const ActionInstance& instance);

} // namespace toy::kit::runtime
