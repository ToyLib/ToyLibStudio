#pragma once

#include "Audio/EventSound.h"
#include "KitCharacter/Combat/AttackPath.h"
#include "KitCharacter/Combat/Health.h"
#include "KitCharacter/Actions/Combat/CastPreset.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include <array>

namespace onitaiji::magakage
{
namespace rt = toy::kit::runtime;

enum class Art { Fire, Drain, Echo, Curse };
inline constexpr auto kCasting = "OniTaiji.ShadowArt";
inline constexpr auto kCurse = "OniTaiji.PeachCurse";

struct Spell
{
    Art art;
    const char* id;
    const char* warning;
    Vector3 color;
    sound::Cue cue;
};

inline const std::array kSpells{
    Spell{Art::Fire, "BlackFireball", "黒炎弾　横へかわそう！", Vector3{.6f, .01f, .12f}, sound::kDarkMist},
    Spell{Art::Drain, "ShadowDrain", "吸命　緑の三方向弾に当たると禍影が回復！", Vector3{.03f, .5f, .15f}, sound::kLife},
    Spell{Art::Echo, "ShadowEcho", "残響　青い三連弾が狙った場所へ戻るな！", Vector3{.03f, .22f, .65f}, sound::kMemory},
    Spell{Art::Curse, "ShadowCurse", "呪印　放射弾の隙間へ！　当たると草原の桃を4秒封印", Vector3{.8f, .16f, .02f}, sound::kPurify}
};

inline void Fire(const rt::CastWave& wave, Art art)
{
    auto& body = wave.body;
    const auto origin = wave.origin;
    auto aim = wave.aim - origin;
    const bool curse = art == Art::Curse;
    const bool drain = art == Art::Drain;
    if (curse)
    {
        aim = Vector3::UnitZ;
    }
    if (aim.LengthSq() < Math::NearZeroEpsilon)
    {
        aim = body.GetForward();
    }
    aim.Normalize();
    toy::IntParameters hit;
    if (curse)
    {
        hit.SetInt(kCurse, 1);
    }
    const auto info = toy::kit::ProjectileShot::MakeCreateInfo(wave.particles, wave.asset.desc, body, hit);
    const int count = curse ? 12 : drain ? 3 : 1;
    for (int i = 0; i < count; ++i)
    {
        const float angle = curse ? (i + .5f) * Math::Pi / 6.f : drain ? (i - 1) * .42f : 0.f;
        const auto direction = Vector3::Transform(aim, Quaternion(Vector3::UnitY, angle));
        // 密着時に十二発が同時命中しないよう、呪印は周囲の輪から外へ放つ。
        const auto start = curse ? origin + direction * 1.9f : origin;
        if (curse && !toy::kit::ClearAttackPath(*wave.app, body, origin, start))
        {
            continue;
        }
        wave.shots.Spawn([drain, &body]
        {
            if (drain && !body.IsDefeated())
            {
                toy::kit::health::Heal(body, 12);
            }
        }, wave.app, start, direction, nullptr, body, wave.asset, info);
    }
    sound::kBlackMark.PlayAt(wave.app, origin);
}

inline void Register(rt::CharacterRegistry& registry)
{
    for (const auto& spell : kSpells)
    {
        rt::CastEffect effect;
        effect.description = spell.warning;
        effect.projectile = spell.id;
        effect.accepts = [](const auto& data, const auto& cast)
        {
            return data.id == "MagakageBoss" && data.role == toy::kit::CharacterRole::Enemy &&
                   std::holds_alternative<toy::kit::CastSeconds>(cast.timing);
        };
        effect.warning = [&spell](toy::Application* app, toy::kit::Character& body, bool active)
        {
            body.SetInt(kCasting, active ? static_cast<int>(spell.art) + 1 : 0);
            if (auto* actor = body.GetActorHandle().Resolve())
            {
                if (auto* skin = actor->GetComponent<toy::SkeletalMeshComponent>())
                {
                    skin->SetGlowColor(active ? spell.color : Vector3::Zero);
                }
            }
            if (active)
            {
                spell.cue.PlayAt(app, body.GetPosition());
            }
        };
        effect.fire = [art = spell.art](const rt::CastWave& wave)
        {
            Fire(wave, art);
        };
        registry.castEffects.emplace(std::string("OniTaiji.") + spell.id, std::move(effect));
    }
}
} // namespace onitaiji::magakage
