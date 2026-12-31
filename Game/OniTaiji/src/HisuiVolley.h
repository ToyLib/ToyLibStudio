#pragma once

#include "Audio/CombatSound.h"
#include "KitCharacter/Combat/AttackPath.h"
#include "KitCharacter/Actions/AttackAction.h"
#include "KitCharacter/Module/CharacterRegistry.h"
#include "KitParticle/ParticleJson.h"
#include "KitProjectile/ProjectileResolver.h"
#include "KitProjectile/ProjectileShots.h"
#include "KitGameplay/MovementUtil.h"
#include "CombatMotion.h"

namespace onitaiji {
namespace rt = toy::kit::runtime;

// 発射動作が終わっても、着弾まで個体の常駐処理で更新する。
struct FeatherFlight
{
    bool enemy{};
    bool combatFlight{};
    bool fired{};
    float airborneSec{};
    toy::kit::Cooldown cooldown;
    toy::kit::Cooldown recovery;
    toy::Application* app{};
    toy::kit::ProjectileAsset asset;
    toy::kit::ProjectileParticles particles;
    toy::kit::ProjectileShots<> shots;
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
        mFlight->fired = true;
        mCooldownSec = mFlight->enemy ? 3.f : request.State().combat.attackCooldownSec;
        return true;
    }

    rt::ActionStatus Update(toy::kit::Character& body, float dt) override
    {
        const auto* target = mTarget.Resolve();
        if (!target || !target->IsActive() || target->IsDefeated() || body.IsDefeated() ||
            !target->GetBodyCollider() || !target->GetBodyCollider()->GetEnabled() ||
            !body.Gravity()->AtAltitude())
        {
            return rt::ActionStatus::Cancelled;
        }
        if (!mCount)
        {
            const auto distance = toy::kit::GetDistanceXZ(body, target->GetPosition());
            if (mFlight->enemy ? distance <= 4.f : distance < 6.f)
            {
                return rt::ActionStatus::Cancelled;
            }
        }
        const float progress = body.MotionPlayer()->GetNormalizedTime();
        while (mCount < 3 && progress >= .38f + .12f * mCount)
        {
            const Vector3 height(0, 1.2f, 0);
            const auto origin = body.GetPosition() + height;
            // 敵は初弾の方向と射程を固定する。後続弾も同じ区間の遮蔽を調べる。
            const auto aim = mFlight->enemy && mCount ? origin + mShotVector : FeatherAim(*target);
            auto direction = aim - origin;
            if (direction.LengthSq() < Math::NearZeroEpsilon || !toy::kit::ClearAttackPath(*mFlight->app, body, origin, aim))
            {
                return rt::ActionStatus::Cancelled;
            }
            if (!mCount)
            {
                mShotVector = direction;
            }
            direction.Normalize();
            using Shot = toy::kit::ProjectileShot;
            const auto info = Shot::MakeCreateInfo(mFlight->particles, mFlight->asset.desc, body, {});
            mFlight->shots.Spawn({}, mFlight->app, origin, direction, nullptr, body, mFlight->asset, info);
            sound::kFeather.PlayAt(mFlight->app, origin);
            ++mCount;
        }
        return mAttack.Update(body, dt);
    }

    std::string Finish(toy::kit::Character& body, const rt::ActionRun& run) noexcept override
    {
        mFlight->cooldown.Start(mCooldownSec);
        return mAttack.Finish(body, run);
    }

private:
    rt::AttackAction mAttack;
    std::shared_ptr<FeatherFlight> mFlight;
    toy::kit::TargetHandle mTarget;
    Vector3 mShotVector{};
    float mCooldownSec{};
    int mCount{};
};

inline void RegisterHisuiVolley(rt::CharacterRegistry& registry)
{
    rt::ActionSpec volley{"OniTaiji.FeatherVolley", "翡翠が羽根を三連射する", {}};
    constexpr float kVolleySec = 1.53f;
    constexpr float kCombatFlightSec = 4.f;
    volley.policy = {{"Movement", "UpperBody"}, 1, false, false, true, kVolleySec};
    volley.catalogOngoing = true;
    registry.RegisterAction(std::move(volley));
    registry.RegisterAction({"OniTaiji.SeekVolleyPath", "射線が遮られた時だけ横滑空を開始する",
        [](toy::kit::Character&, const rt::ActionRequest&)
        {
            return false;
        }, false, false, {}, true, {{"Movement"}}});
    registry.RegisterAction({"OniTaiji.WaitVolley", "仲間は羽根の再使用待ちに滞空し、敵は着地硬直中に対象を見守る",
        [](toy::kit::Character&, const rt::ActionRequest&)
        {
            return false;
        }});
    registry.RegisterAction({"OniTaiji.VolleyTakeOff", "仲間の翡翠が三連射のため離陸する",
        [](toy::kit::Character&, const rt::ActionRequest&)
        {
            return false;
        }, false, false, {}, false, {{"Movement"}}});
    registry.binders.emplace_back([](auto& bindings, toy::Application* app, auto& shooter, const auto& data)
    {
        const bool enemy = data.id == "Hisui" && data.role == toy::kit::CharacterRole::Enemy && data.flight;
        const bool ally = data.id == "HisuiCompanion" && data.role == toy::kit::CharacterRole::Companion && data.flight;
        if (!enemy && !ally)
        {
            return rt::CharacterRegistry::Resident{};
        }
        auto* assets = app->GetAssetManager();
        const auto index = FindCombatMotion(*assets, data.model, "FeatherVolley");
        if (!index)
        {
            return rt::CharacterRegistry::Resident{};
        }
        auto flight = std::make_shared<FeatherFlight>();
        flight->app = app;
        flight->enemy = enemy;
        auto& takeOff = bindings.actions.at("ToyKit.TakeOff");
        auto& combat = enemy ? takeOff : bindings.actions.at("OniTaiji.VolleyTakeOff");
        // 接地したフレームで追従へ移る場合も、前の戦闘飛行の時間を引き継がない。
        const auto launch = [flight, start = takeOff.handler](bool forCombat)
        {
            return [flight, start, forCombat](auto& body, const auto& request)
            {
                if (!start(body, request))
                {
                    return false;
                }
                sound::kWing.PlayAt(flight->app, body.GetPosition());
                flight->combatFlight = forCombat;
                flight->airborneSec = 0;
                flight->fired = false;
                return true;
            };
        };
        if (ally)
        {
            takeOff.handler = launch(false);
            bindings.actions.at("OniTaiji.WaitVolley").handler =
                [flight, hover = bindings.actions.at("ToyKit.Hover").handler](auto& body, const auto& request)
            {
                return flight->cooldown.IsActive() && body.Gravity()->AtAltitude() && hover(body, request);
            };
            bindings.inheritFlight = [flight](const rt::BehaviorContext& context, const rt::Transition& change)
            {
                const auto* target = context.target.Resolve();
                if (context.owner != "Follow" || change.to != "Battle" || change.reason != "ToyKit.TargetSeen" ||
                    !target || !target->IsActive() || target->IsDefeated() || flight->combatFlight || flight->fired)
                {
                    return false;
                }
                // 追従の飛行時間は戦闘の制限に含めず、前回の再使用待ちは維持する。
                flight->combatFlight = true;
                flight->airborneSec = 0;
                return true;
            };
        }
        combat.handler = launch(true);
        combat.canStart = [flight](const auto&, const auto&)
        {
            return flight->airborneSec == 0 && flight->cooldown.IsReady() && flight->recovery.IsReady();
        };
        if (enemy)
        {
            bindings.actions.at("OniTaiji.WaitVolley").handler =
                [flight, observe = bindings.actions.at("ToyKit.Observe").handler](auto& body, const auto& request)
            {
                // 接地直後は常駐処理が硬直時間を設定するより先に Lua が動く。
                return body.IsGrounded() && (flight->combatFlight || flight->recovery.IsActive()) &&
                       observe(body, request);
            };
            auto& melee = bindings.actions.at("ToyKit.Melee");
            melee.canStart = [flight, check = melee.canStart](const auto& body, const auto& request)
            {
                return body.IsGrounded() && flight->airborneSec == 0 && flight->recovery.IsReady() &&
                       (!check || check(body, request));
            };
        }
        // 撃破された仲間は退場せず、常駐処理の更新も止まる。
        shooter.OnDamaged().Connect([weak = std::weak_ptr(flight), &shooter](const auto&)
        {
            if (auto active = weak.lock(); active && shooter.IsDefeated())
            {
                active->shots.Deactivate();
            }
        });
        shooter.OnDespawnStarted().Connect([weak = std::weak_ptr(flight)](const auto&)
        {
            if (auto active = weak.lock())
            {
                active->shots.Deactivate();
            }
        });
        const toy::kit::DefinitionPaths paths(*assets);
        flight->asset = rt::ResolveProjectile(paths, paths.Source(paths.Projectile(enemy ? "HisuiBossFeather" : "Feather")));
        flight->particles.flight = toy::kit::LoadParticle(paths, flight->asset.desc.particle);
        toy::kit::AttackTiming timing{.38f, .7f};
        timing.useHitbox = false;
        const rt::AttackSpec attack{*index, data.motions.custom.at("hover"), timing,
                                    false, toy::AnimFlags::None, true, false};
        auto& action = bindings.actions.at("OniTaiji.FeatherVolley");
        enum class Aim { Unavailable, Blocked, Clear };
        const auto aim = [app, flight](const auto& body, const rt::ActionRequest& request)
        {
            const auto* target = request.target;
            if (!flight->combatFlight || flight->fired || !flight->cooldown.IsReady() ||
                !body.Gravity() || !body.Gravity()->AtAltitude() ||
                flight->airborneSec + kVolleySec + request.dt >= kCombatFlightSec ||
                !target || !target->IsActive() || target->IsDefeated() ||
                !target->GetBodyCollider() || !target->GetBodyCollider()->GetEnabled())
            {
                return Aim::Unavailable;
            }
            const auto origin = body.GetPosition() + Vector3(0, 1.2f, 0);
            return toy::kit::ClearAttackPath(*app, body, origin, FeatherAim(*target)) ? Aim::Clear : Aim::Blocked;
        };
        action.canStart = [aim](const auto& body, const auto& request)
        {
            return aim(body, request) == Aim::Clear;
        };
        bindings.actions.at("OniTaiji.SeekVolleyPath").handler =
            [aim, glide = bindings.actions.at("ToyKit.Glide").handler](auto& body, const auto& request)
        {
            return aim(body, request) == Aim::Blocked && glide(body, request);
        };
        action.create = [attack, flight]
        {
            return std::make_unique<HisuiVolley>(attack, flight);
        };
        return rt::CharacterRegistry::Resident{flight, [flight, &shooter](float dt)
        {
            if (shooter.IsDefeated())
            {
                flight->shots.Deactivate();
                return;
            }
            flight->cooldown.Update(dt);
            flight->recovery.Update(dt);
            auto* gravity = shooter.Gravity();
            if (flight->combatFlight && gravity && gravity->IsAltitudeControlled())
            {
                flight->airborneSec += dt;
                if (flight->airborneSec >= kCombatFlightSec)
                {
                    gravity->BeginLanding();
                }
            }
            else if (flight->combatFlight && shooter.IsGrounded())
            {
                if (flight->enemy)
                {
                    flight->recovery.Start(1.5f);
                }
                flight->combatFlight = false;
                flight->airborneSec = 0;
                flight->fired = false;
            }
            flight->shots.Update(dt, nullptr);
        }};
    });
}
} // namespace onitaiji
