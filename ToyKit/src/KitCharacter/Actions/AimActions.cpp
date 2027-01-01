#include "RegisterActions.h"
#include "ActionTarget.h"
#include "KitCharacter/Combat/AttackPath.h"

namespace toy::kit::runtime
{
namespace
{
struct AimState
{
    bool flying{};
    bool shifting{};
    float elapsed{};
    Cooldown recovery{};
};

constexpr float kFlightLimitSec{4.f};
constexpr float kLandingRecoverySec{1.5f};
}

void RegisterAimActions(CharacterRegistry& registry, const ProjectileAttackDesc& attack)
{
    // 地上と空中で同じ判断を使い、実際の移動は標準 Action に委ねる。
    auto add = [&](const char* id, const char* description, const char* ground, const char* air)
    {
        auto spec = registry.actions.at(attack.airborne ? air : ground);
        spec.id = id;
        spec.description = description;
        registry.RegisterAction(std::move(spec));
    };
    add("ToyKit.BeginAim", "射撃の構えに入る。空中射撃では離陸する", "ToyKit.Observe", "ToyKit.TakeOff");
    add("ToyKit.Aim", "射撃位置で対象を向く", "ToyKit.Observe", "ToyKit.Hover");
    add("ToyKit.EndAim", "射撃の構えを解く。空中射撃では着地する", "ToyKit.Observe", "ToyKit.Land");
    add("ToyKit.SeekShotPath", "射線が遮られたら横移動する", "ToyKit.Strafe", "ToyKit.Glide");
    add("ToyKit.WaitForShot", "再使用待ちまたは着地硬直中に対象を向く", "ToyKit.Observe", "ToyKit.Hover");
}

CharacterRegistry::Resident BindAimActions(CharacterRegistry& registry, Application& app, Character& body,
                                          const CharacterDesc& data, const CharacterRegistry::ActionUsers& users)
{
    const auto& attack = *data.projectileAttack;
    const bool air = attack.airborne;
    const bool enemy = data.role == CharacterRole::Enemy;
    auto state = std::make_shared<AimState>();
    auto cooldown = registry.projectileCooldown;
    auto& actions = registry.actions;
    auto& begin = actions.at("ToyKit.BeginAim");
    begin.canStart = [state, cooldown](const auto&, const auto&)
    {
        return !state->flying && cooldown->IsReady() && state->recovery.IsReady();
    };
    begin.handler = [state, air, start = actions.at(air ? "ToyKit.TakeOff" : "ToyKit.Observe").handler]
        (auto& actor, const auto& request)
    {
        if (!start(actor, request))
        {
            return false;
        }
        state->flying = air;
        state->elapsed = 0;
        state->shifting = false;
        return true;
    };

    // 追従中の飛行時間は戦闘の制限に含めない。ステート名には依存しない。
    if (air && !enemy && users.contains("ToyKit.FollowLeader"))
    {
        // 着地フレームのうちに追従へ戻った場合も、前回の戦闘飛行を切り離す。
        auto& takeOff = actions.at("ToyKit.TakeOff").handler;
        takeOff = [state, launch = takeOff](auto& actor, const auto& request)
        {
            if (!launch(actor, request))
            {
                return false;
            }
            state->flying = false;
            state->elapsed = 0;
            state->shifting = false;
            return true;
        };
        registry.inheritFlight = [state, from = users.at("ToyKit.FollowLeader"), to = users.at("ToyKit.BeginAim"),
                                  previous = registry.inheritFlight](const BehaviorContext& context, const Transition& change)
        {
            if (change.reason != "ToyKit.TargetSeen" || !context.HasTarget() || state->flying ||
                std::ranges::find(from, context.owner) == from.end() || std::ranges::find(to, change.to) == to.end())
            {
                return previous && previous(context, change);
            }
            state->flying = true;
            state->elapsed = 0;
            return true;
        };
    }
    if (air && enemy)
    {
        auto& melee = actions.at("ToyKit.Melee");
        melee.canStart = [state, check = melee.canStart](const auto& actor, const auto& request)
        {
            return actor.IsGrounded() && !state->flying && state->recovery.IsReady() && (!check || check(actor, request));
        };
    }

    auto& wait = actions.at("ToyKit.WaitForShot");
    wait.handler = actions.at(air && !enemy ? "ToyKit.Hover" : "ToyKit.Observe").handler;
    wait.canStart = [state, cooldown, air, enemy](const auto& actor, const auto&)
    {
        if (air && enemy)
        {
            return actor.IsGrounded() && (state->flying || state->recovery.IsActive());
        }
        return cooldown->IsActive() && (!air || (actor.Gravity() && actor.Gravity()->AtAltitude()));
    };
    const auto ready = [state, air, duration = attack.duration](const ActionRequest& request)
    {
        return !air || (state->flying && state->elapsed + duration + request.dt < kFlightLimitSec);
    };
    auto& shot = actions.at("ToyKit.ProjectileAttack");
    shot.canStart = [ready, check = shot.canStart](const auto& actor, const auto& request)
    {
        return ready(request) && check(actor, request);
    };
    auto& aim = actions.at("ToyKit.Aim");
    aim.handler = [state, face = aim.handler](auto& actor, const auto& request)
    {
        state->shifting = false;
        return face(actor, request);
    };
    auto& seek = actions.at("ToyKit.SeekShotPath");
    seek.handler = [state, &app, cooldown, ready, height = attack.height, move = seek.handler]
        (auto& actor, const ActionRequest& request)
    {
        const auto* target = request.target;
        if (!ValidActionTarget(target) || !target->GetBodyCollider() || !target->GetBodyCollider()->GetEnabled())
        {
            return false;
        }
        if (!state->shifting && (!ready(request) || cooldown->IsActive() || ClearProjectilePath(app, actor, *target, height)))
        {
            return false;
        }
        state->shifting = move(actor, request);
        return state->shifting;
    };
    return {state, [state, &body, enemy](float dt)
    {
        state->recovery.Update(dt);
        if (!state->flying)
        {
            return;
        }
        if (auto* gravity = body.Gravity(); gravity && gravity->IsAltitudeControlled())
        {
            state->elapsed += dt;
            if (state->elapsed >= kFlightLimitSec)
            {
                gravity->BeginLanding();
            }
        }
        else if (body.IsGrounded())
        {
            if (enemy)
            {
                state->recovery.Start(kLandingRecoverySec);
            }
            state->flying = false;
            state->elapsed = 0;
        }
    }};
}
}
