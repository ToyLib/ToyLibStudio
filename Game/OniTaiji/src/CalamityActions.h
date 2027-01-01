#pragma once

#include "Audio/CombatSound.h"
#include "Audio/EventSound.h"
#include "KitCharacter/Actions/Combat/CastPreset.h"
#include "KitCharacter/Combat/AttackPath.h"

namespace onitaiji
{
namespace rt = toy::kit::runtime;

inline void FireWingPair(const rt::CastWave& wave)
{
    auto& body = wave.body;
    const auto facing = body.GetForward();
    const Vector3 side(facing.z, 0, -facing.x);
    const auto info = toy::kit::ProjectileShot::MakeCreateInfo(wave.particles, wave.asset.desc, body, {});
    for (float sign : {-1.f, 1.f})
    {
        const auto origin = wave.origin + side * (sign * (2.f + .4f * wave.index)) +
            Vector3(0, 2.8f - .8f * wave.index, 0);
        auto direction = wave.aim - origin;
        if (direction.LengthSq() < Math::NearZeroEpsilon ||
            !toy::kit::ClearAttackPath(*wave.app, body, origin, wave.aim))
        {
            continue;
        }
        direction.Normalize();
        wave.shots.Spawn({}, wave.app, origin, direction, nullptr, body, wave.asset, info);
    }
    sound::kFeather.PlayAt(wave.app, body.GetPosition());
}

inline void RegisterCalamityActions(rt::CharacterRegistry& registry)
{
    for (bool wings : {true, false})
    {
        rt::CastEffect effect;
        effect.description = wings ? "六枚の翼から左右一対ずつ赤い刃を放つ" : "胸の核から予告線に沿って紅蓮砲を放つ";
        effect.accepts = [wings](const auto& data, const auto& cast)
        {
            const auto* motion = std::get_if<toy::kit::CastMotion>(&cast.timing);
            return data.id == "CalamityAwakened" && data.role == toy::kit::CharacterRole::Enemy &&
                   motion && motion->useHitbox != wings && cast.waves == (wings ? 3 : 0);
        };
        effect.warning = [wings](toy::Application* app, toy::kit::Character& body, bool active)
        {
            body.SetInt("OniTaiji.CalamityAttack", active ? (wings ? 1 : 2) : 0);
            if (active)
            {
                (wings ? sound::kWing : sound::kResonance).PlayAt(app, body.GetPosition());
            }
        };
        if (wings)
        {
            effect.projectile = "WingShard";
            effect.fire = FireWingPair;
        }
        registry.castEffects.emplace(wings ? "OniTaiji.WingVolley" : "OniTaiji.CoreBeam", std::move(effect));
    }
}
} // namespace onitaiji
