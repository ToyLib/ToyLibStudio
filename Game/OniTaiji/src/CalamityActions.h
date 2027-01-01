#pragma once

#include "Audio/CombatSound.h"
#include "Audio/EventSound.h"
#include "KitCharacter/Actions/AttackAction.h"
#include "KitCharacter/Combat/AttackPath.h"
#include "KitCharacter/Module/CharacterRegistry.h"
#include "KitParticle/ParticleJson.h"
#include "KitProjectile/ProjectileResolver.h"
#include "KitProjectile/ProjectileShots.h"

namespace onitaiji
{
namespace rt = toy::kit::runtime;

struct WingShards
{
    toy::kit::ProjectileAsset asset;
    toy::kit::ProjectileParticles particles;
    toy::kit::ProjectileShots<> shots;
};

class CalamityAttack final : public rt::ActionInstance
{
public:
    CalamityAttack(rt::AttackSpec spec, toy::Application* app, std::shared_ptr<WingShards> shards)
        : mAttack(spec), mApp(app), mShards(std::move(shards)) {}

    bool TryStart(toy::kit::Character& body, const rt::ActionRequest& request) override
    {
        if (!request.target || !request.target->IsActive() || request.target->IsDefeated() ||
            !request.target->GetBodyCollider())
        {
            return false;
        }
        mAim = request.target->GetBodyCollider()->GetCenterPosition();
        if (!toy::kit::ClearAttackPath(*mApp, body, body.GetPosition() + Vector3(0, 2, 0), mAim) ||
            !mAttack.TryStart(body, request))
        {
            return false;
        }
        body.SetInt("OniTaiji.CalamityAttack", mShards ? 1 : 2);
        (mShards ? sound::kWing : sound::kResonance).PlayAt(mApp, body.GetPosition());
        return true;
    }

    rt::ActionStatus Update(toy::kit::Character& body, float dt) override
    {
        if (mShards && body.IsAttacking() && !body.IsDefeated())
        {
            // 上段から左右一対ずつ。予告後に動いた相手を追い直さない。
            const float progress = body.MotionPlayer()->GetNormalizedTime();
            while (mPair < 3 && progress >= .35f + .16f * mPair)
            {
                FirePair(body);
                ++mPair;
            }
        }
        return mAttack.Update(body, dt);
    }

    std::string Finish(toy::kit::Character& body, const rt::ActionRun& run) noexcept override
    {
        body.SetInt("OniTaiji.CalamityAttack", 0);
        return mAttack.Finish(body, run);
    }

private:
    void FirePair(toy::kit::Character& body)
    {
        const auto facing = body.GetForward();
        const Vector3 side(facing.z, 0, -facing.x);
        const auto info = toy::kit::ProjectileShot::MakeCreateInfo(mShards->particles, mShards->asset.desc, body, {});
        for (float sign : {-1.f, 1.f})
        {
            const auto origin = body.GetPosition() + side * (sign * (2.f + .4f * mPair)) +
                Vector3(0, 4.8f - .8f * mPair, 0);
            auto direction = mAim - origin;
            if (direction.LengthSq() < Math::NearZeroEpsilon ||
                !toy::kit::ClearAttackPath(*mApp, body, origin, mAim))
            {
                continue;
            }
            direction.Normalize();
            mShards->shots.Spawn({}, mApp, origin, direction, nullptr, body, mShards->asset, info);
        }
        sound::kFeather.PlayAt(mApp, body.GetPosition());
    }

    rt::AttackAction mAttack;
    toy::Application* mApp{};
    std::shared_ptr<WingShards> mShards;
    Vector3 mAim{};
    int mPair{};
};

inline void RegisterCalamityActions(rt::CharacterRegistry& registry)
{
    const auto add = [&](std::string id, std::string description)
    {
        rt::ActionSpec spec{id, description, {}};
        spec.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
        spec.catalogOngoing = true;
        registry.RegisterAction(std::move(spec));
    };
    add("OniTaiji.WingVolley", "六枚の翼から左右一対ずつ赤い刃を放つ");
    add("OniTaiji.CoreBeam", "胸の核から予告線に沿って紅蓮砲を放つ");
    registry.binders.emplace_back([](auto& bindings, toy::Application* app, auto& body, const auto& data)
    {
        if (data.id != "CalamityAwakened" || data.role != toy::kit::CharacterRole::Enemy)
        {
            return rt::CharacterRegistry::Resident{};
        }
        auto shards = std::make_shared<WingShards>();
        const toy::kit::DefinitionPaths paths(*app->GetAssetManager());
        shards->asset = rt::ResolveProjectile(paths, paths.Source(paths.Projectile("WingShard")));
        shards->particles.flight = toy::kit::LoadParticle(paths, shards->asset.desc.particle);
        toy::kit::AttackTiming volley{.35f, .8f};
        volley.useHitbox = false;
        const rt::AttackSpec wings{data.motions.custom.at("wingVolley"), data.ResolveMotions().idle, volley,
                                   false, toy::AnimFlags::None, true, false};
        const rt::AttackSpec beam{data.motions.custom.at("coreBeam"), data.ResolveMotions().idle, {.605f, .79f},
                                  false, toy::AnimFlags::None, true, false};
        bindings.actions.at("OniTaiji.WingVolley").create = [app, wings, shards]
        {
            return std::make_unique<CalamityAttack>(wings, app, shards);
        };
        bindings.actions.at("OniTaiji.CoreBeam").create = [app, beam]
        {
            return std::make_unique<CalamityAttack>(beam, app, nullptr);
        };
        body.OnDespawnStarted().Connect([weak = std::weak_ptr(shards)](const auto&)
        {
            if (auto flight = weak.lock())
            {
                flight->shots.Deactivate();
            }
        });
        return rt::CharacterRegistry::Resident{shards, [shards, &body](float dt)
        {
            if (body.IsDefeated())
            {
                shards->shots.Deactivate();
                return;
            }
            shards->shots.Update(dt, nullptr);
        }};
    });
}
} // namespace onitaiji
