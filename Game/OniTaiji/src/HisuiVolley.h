#pragma once

#include "CompanionCombat.h"
#include "KitCharacter/Actions/AttackAction.h"
#include "KitCharacter/Module/CharacterRegistry.h"
#include "KitParticle/ParticleJson.h"
#include "KitProjectile/ProjectileResolver.h"
#include "KitProjectile/ProjectileShot.h"
#include "Asset/Animation/AnimationClip.h"
#include "Asset/AssetManager.h"

namespace onitaiji {
namespace rt = toy::kit::runtime;

// 発射動作が終わっても、着弾まで個体の常駐処理で更新する。
struct FeatherFlight
{
    toy::Application* app{};
    toy::kit::ProjectileAsset asset;
    toy::kit::ProjectileParticles particles;
    std::vector<std::unique_ptr<toy::kit::ProjectileShot>> shots;
};

// 大型の敵は足元に判定がないため、体の中心に近い被弾部位を狙う。
inline Vector3 FeatherAim(const toy::kit::Prefab& target)
{
    const auto* character = dynamic_cast<const toy::kit::Character*>(&target);
    const auto center = target.GetBodyCollider()->GetCenterPosition();
    if (!character || character->Hurtboxes().empty())
    {
        return center;
    }
    const auto parts = character->Hurtboxes();
    const auto part = std::ranges::min_element(parts, {}, [center](const auto* box)
    {
        return (box->GetCenterPosition() - center).LengthSq();
    });
    return (*part)->GetCenterPosition();
}

inline bool ClearFeatherPath(toy::Application& app, const toy::kit::Character& body,
                             const Vector3& origin, const Vector3& aim)
{
    if (!ClearAttackPath(app, body, origin, aim))
    {
        return false;
    }
    // 壁コライダーのない山の尾根にも射線を通さない。
    const auto& terrain = app.GetPhysWorld()->Terrain();
    const auto delta = aim - origin;
    const int steps = static_cast<int>(std::ceil(delta.Length() / .2f));
    for (int i = 1; i < steps; ++i)
    {
        const auto point = origin + delta * (static_cast<float>(i) / steps);
        toy::GroundHit hit;
        if (terrain.HighestAt(point, hit) && hit.y >= point.y)
        {
            return false;
        }
    }
    return true;
}

class HisuiVolley final : public rt::ActionInstance
{
public:
    HisuiVolley(rt::AttackSpec attack, std::shared_ptr<FeatherFlight> flight)
        : mAttack(attack), mFlight(std::move(flight)) {}

    bool TryStart(toy::kit::Character& body, const rt::ActionRequest& request) override
    {
        if (!request.target || !mAttack.TryStart(body, request))
        {
            return false;
        }
        mTarget = request.target->GetTargetHandle();
        return true;
    }

    rt::ActionStatus Update(toy::kit::Character& body, float dt) override
    {
        const auto* target = mTarget.Resolve();
        if (!target || !target->IsActive() || target->IsDefeated() || body.IsDefeated())
        {
            return rt::ActionStatus::Cancelled;
        }
        const float progress = body.MotionPlayer()->GetNormalizedTime();
        while (mCount < 3 && progress >= .38f + .12f * mCount)
        {
            const Vector3 height(0, 1.2f, 0);
            const auto origin = body.GetPosition() + height;
            const auto aim = FeatherAim(*target);
            auto direction = aim - origin;
            if (direction.LengthSq() < Math::NearZeroEpsilon || !ClearFeatherPath(*mFlight->app, body, origin, aim))
            {
                return rt::ActionStatus::Cancelled;
            }
            direction.Normalize();
            using Shot = toy::kit::ProjectileShot;
            const auto info = Shot::MakeCreateInfo(mFlight->particles, mFlight->asset.desc, body, {});
            mFlight->shots.push_back(std::make_unique<Shot>(mFlight->app, origin, direction, nullptr,
                                                          body, mFlight->asset, info));
            ++mCount;
        }
        return mAttack.Update(body, dt);
    }

    std::string Finish(toy::kit::Character& body, const rt::ActionRun& run) noexcept override
    {
        return mAttack.Finish(body, run);
    }

private:
    rt::AttackAction mAttack;
    std::shared_ptr<FeatherFlight> mFlight;
    toy::kit::TargetHandle mTarget;
    int mCount{};
};

inline void RegisterHisuiVolley(rt::CharacterRegistry& registry)
{
    rt::ActionSpec volley{"OniTaiji.FeatherVolley", "翡翠が羽根を三連射する", {}};
    volley.policy = {{"Movement", "UpperBody"}, 1, false, false, true, 1.53f};
    volley.catalogOngoing = true;
    registry.RegisterAction(std::move(volley));
    registry.binders.emplace_back([](auto& bindings, toy::Application* app, auto& shooter, const auto& data)
    {
        if (data.id != "HisuiCompanion" || data.role != toy::kit::CharacterRole::Companion)
        {
            return rt::CharacterRegistry::Resident{};
        }
        auto* assets = app->GetAssetManager();
        const auto [mount, path] = assets->SplitPath(data.model);
        const auto mesh = assets->GetMesh(mount, path);
        if (!mesh)
        {
            return rt::CharacterRegistry::Resident{};
        }
        const auto& clips = mesh->GetAnimationClips();
        const auto it = std::ranges::find(clips, "FeatherVolley", &toy::AnimationClip::mName);
        if (it == clips.end())
        {
            return rt::CharacterRegistry::Resident{};
        }
        auto flight = std::make_shared<FeatherFlight>();
        flight->app = app;
        shooter.OnDespawnStarted().Connect([weak = std::weak_ptr(flight)](const auto&)
        {
            if (auto active = weak.lock())
            {
                for (auto& shot : active->shots)
                {
                    shot->Body().SetCollisionEnabled(false);
                    shot->Body().SetVisible(false);
                }
            }
        });
        const toy::kit::DefinitionPaths paths(*assets);
        flight->asset = rt::ResolveProjectile(paths, paths.Source(paths.Projectile("Feather")));
        flight->particles.flight = toy::kit::LoadParticle(paths, flight->asset.desc.particle);
        toy::kit::AttackTiming timing{.38f, .7f};
        timing.useHitbox = false;
        const rt::AttackSpec attack{static_cast<int>(it - clips.begin()), data.motions.idle, timing,
                                    false, toy::AnimFlags::None, true, false};
        auto& action = bindings.actions.at("OniTaiji.FeatherVolley");
        action.canStart = [app](const auto& body, const rt::ActionRequest& request)
        {
            const auto* target = request.target;
            const Vector3 height(0, 1.2f, 0);
            return target && target->IsActive() && !target->IsDefeated() && target->GetBodyCollider() &&
                   ClearFeatherPath(*app, body, body.GetPosition() + height, FeatherAim(*target));
        };
        action.create = [attack, flight]
        {
            return std::make_unique<HisuiVolley>(attack, flight);
        };
        return rt::CharacterRegistry::Resident{flight, [flight](float dt)
        {
            std::erase_if(flight->shots, [dt](auto& shot)
            {
                shot->Update(dt, nullptr);
                return shot->IsFinished();
            });
        }};
    });
}
} // namespace onitaiji
