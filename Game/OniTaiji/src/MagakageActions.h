#pragma once

#include "Audio/EventSound.h"
#include "KitCharacter/Combat/AttackPath.h"
#include "KitCharacter/Combat/Health.h"
#include "KitCharacter/Module/CharacterRegistry.h"
#include "KitGameplay/MovementUtil.h"
#include "KitParticle/ParticleJson.h"
#include "KitProjectile/ProjectileResolver.h"
#include "KitProjectile/ProjectileShots.h"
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
    float windup;
};

inline const std::array kSpells{
    Spell{Art::Fire, "BlackFireball", "黒炎弾　横へかわそう！", Vector3{.6f, .01f, .12f}, sound::kDarkMist, 1.1f},
    Spell{Art::Drain, "ShadowDrain", "吸命　緑の三方向弾に当たると禍影が回復！", Vector3{.03f, .5f, .15f}, sound::kLife, 1.3f},
    Spell{Art::Echo, "ShadowEcho", "残響　青い三連弾が狙った場所へ戻るな！", Vector3{.03f, .22f, .65f}, sound::kMemory, 1.1f},
    Spell{Art::Curse, "ShadowCurse", "呪印　放射弾の隙間へ！　当たると草原の桃を4秒封印", Vector3{.8f, .16f, .02f}, sound::kPurify, 1.6f}
};

struct Magic
{
    toy::kit::ProjectileAsset asset;
    toy::kit::ProjectileParticles particles;
    toy::kit::ProjectileShots<> shots;
    int charge{};
    int release{};
    int idle{};
};

class Cast final : public rt::ActionInstance
{
public:
    Cast(toy::Application* app, const Spell& spell, std::shared_ptr<Magic> magic)
        : mApp(app), mSpell(spell), mMagic(std::move(magic)) {}

    bool TryStart(toy::kit::Character& body, const rt::ActionRequest& request) override
    {
        if (!body.IsMovable() || body.IsDefeated() || !request.target || request.target->IsDefeated() ||
            !request.target->GetBodyCollider())
        {
            return false;
        }
        // 詠唱開始時に照準を固定し、残響の二発目以降も追尾しない。
        mAim = request.target->GetBodyCollider()->GetCenterPosition();
        if (!toy::kit::ClearAttackPath(*mApp, body, Origin(body), mAim))
        {
            return false;
        }
        toy::kit::FaceTowardPointXZ(body, mAim);
        body.SetInt(kCasting, static_cast<int>(mSpell.art) + 1);
        body.CrossFadeAnimation(mMagic->charge, .12f);
        if (auto* skin = body.GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>())
        {
            skin->SetGlowColor(mSpell.color);
        }
        mSpell.cue.PlayAt(mApp, body.GetPosition());
        return true;
    }

    rt::ActionStatus Update(toy::kit::Character& body, float dt) override
    {
        if (body.IsDefeated() || !body.IsActive())
        {
            return rt::ActionStatus::Cancelled;
        }
        mTime += dt;
        const int waves = mSpell.art == Art::Echo ? 3 : 1;
        while (mWave < waves && mTime >= mSpell.windup + .4f * mWave)
        {
            if (mWave == 0)
            {
                body.PlayAnimationOnce(mMagic->release, mMagic->idle);
            }
            Fire(body);
            ++mWave;
        }
        return mTime >= mSpell.windup + .4f * waves ? rt::ActionStatus::Completed : rt::ActionStatus::Running;
    }

    std::string Finish(toy::kit::Character& body, const rt::ActionRun&) noexcept override
    {
        body.SetInt(kCasting, 0);
        if (auto* actor = body.GetActorHandle().Resolve())
        {
            if (auto* skin = actor->GetComponent<toy::SkeletalMeshComponent>())
            {
                skin->SetGlowColor(Vector3::Zero);
            }
        }
        return {};
    }

private:
    static Vector3 Origin(const toy::kit::Character& body)
    {
        return body.GetPosition() + Vector3(0, 1.4f, 0);
    }

    void Fire(toy::kit::Character& body)
    {
        const auto origin = Origin(body);
        auto aim = mAim - origin;
        const bool curse = mSpell.art == Art::Curse;
        const bool drain = mSpell.art == Art::Drain;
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
        const auto info = toy::kit::ProjectileShot::MakeCreateInfo(mMagic->particles, mMagic->asset.desc, body, hit);
        const int count = curse ? 12 : drain ? 3 : 1;
        for (int i = 0; i < count; ++i)
        {
            const float angle = curse ? (i + .5f) * Math::Pi / 6.f : drain ? (i - 1) * .42f : 0.f;
            const auto direction = Vector3::Transform(aim, Quaternion(Vector3::UnitY, angle));
            // 密着時に十二発が同時命中しないよう、呪印は周囲の輪から外へ放つ。
            const auto start = curse ? origin + direction * 1.9f : origin;
            if (curse && !toy::kit::ClearAttackPath(*mApp, body, origin, start))
            {
                continue;
            }
            mMagic->shots.Spawn([drain, &body]
            {
                if (drain && !body.IsDefeated())
                {
                    toy::kit::health::Heal(body, 12);
                }
            }, mApp, start, direction, nullptr, body, mMagic->asset, info);
        }
        sound::kBlackMark.PlayAt(mApp, origin);
    }

    toy::Application* mApp{};
    const Spell& mSpell;
    std::shared_ptr<Magic> mMagic;
    Vector3 mAim{};
    float mTime{};
    int mWave{};
};

inline void Register(rt::CharacterRegistry& registry)
{
    for (const auto& spell : kSpells)
    {
        const auto id = std::string("OniTaiji.") + spell.id;
        rt::ActionSpec spec{id, spell.warning, {}};
        spec.policy = {{"Movement", "UpperBody"}, 1, false, false, false};
        spec.catalogOngoing = true;
        registry.RegisterAction(std::move(spec));
        registry.binders.emplace_back([id, &spell](auto& bindings, toy::Application* app, auto& body, const auto& data)
        {
            if (data.id != "MagakageBoss" || data.role != toy::kit::CharacterRole::Enemy)
            {
                return rt::CharacterRegistry::Resident{};
            }
            auto magic = std::make_shared<Magic>();
            const toy::kit::DefinitionPaths paths(*app->GetAssetManager());
            magic->asset = rt::ResolveProjectile(paths, paths.Source(paths.Projectile(spell.id)));
            magic->particles.flight = toy::kit::LoadParticle(paths, magic->asset.desc.particle);
            magic->charge = data.motions.custom.at("charge");
            magic->release = data.motions.custom.at("release");
            magic->idle = data.ResolveMotions().idle;
            bindings.actions.at(id).create = [app, &spell, magic]
            {
                return std::make_unique<Cast>(app, spell, magic);
            };
            body.OnDespawnStarted().Connect([weak = std::weak_ptr(magic)](const auto&)
            {
                if (auto state = weak.lock())
                {
                    state->shots.Deactivate();
                }
            });
            return rt::CharacterRegistry::Resident{magic, [magic, &body](float dt)
            {
                if (body.IsDefeated())
                {
                    magic->shots.Deactivate();
                    return;
                }
                magic->shots.Update(dt, nullptr);
            }};
        });
    }
}
} // namespace onitaiji::magakage
