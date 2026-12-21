#include "KitBehavior/Presets/GuardBehavior.h"
#include "KitBehavior/Actions/ChaseAction.h"
#include "KitBehavior/Actions/IdleAction.h"
#include "KitBehavior/Actions/ObserveAction.h"
#include "KitBehavior/Actions/ReturnAction.h"

namespace toy::kit {

GuardBehavior::GuardBehavior(const GuardBehaviorDesc& desc)
    : CompositeBehavior(State::Idle)
{
    const auto atHome = [](const ActionContext& ctx)
    {
        return NearXZ(ctx.body.GetPosition(), ctx.homePosition, 0.001f);
    };
    const auto inTerritory = [radius = desc.guardRadius, lost = desc.loseDistance](const ActionContext& ctx)
    {
        return ctx.target && ctx.TargetDistance() <= lost &&
               NearXZ(ctx.body.GetPosition(), ctx.homePosition, radius) &&
               NearXZ(ctx.target->GetPosition(), ctx.homePosition, radius);
    };
    const auto visible = [inTerritory](const ActionContext& ctx)
    {
        return inTerritory(ctx) && ctx.body.CanSee(*ctx.target);
    };

    AddAction(State::Idle, std::make_unique<IdleAction>(
        desc.idleAnim, desc.animBlendSec, IdleAction::Facing::Keep));
    AddAction(State::Alert, std::make_unique<ObserveAction>(
        desc.alertAnim, desc.animBlendSec, desc.loseDistance), desc.alertDuration, desc.alertDuration);
    // 遷移判定は移動後のため、範囲外へ出た相手への最後の一歩もここで止める。
    auto chase = std::make_unique<ChaseAction>(desc.chaseAnim, std::nullopt, desc.animBlendSec,
        desc.chaseSpeed, desc.stopRange, [inTerritory, stop = desc.stopRange](const ActionContext& ctx)
        {
            return inTerritory(ctx) ? stop : Math::Infinity;
        });
    chase->ClampToStopRange();
    AddAction(State::Chase, std::move(chase));
    AddAction(State::Return, std::make_unique<ReturnAction>(
        desc.returnAnim, desc.animBlendSec, desc.returnSpeed));

    AddTransition(State::Idle, State::Alert, visible, "intruder");
    AddTransition(State::Alert, State::Idle, [visible, atHome](const ActionContext& ctx)
    {
        return atHome(ctx) && !visible(ctx);
    }, "lost at home");
    AddTransition(State::Alert, State::Return, [visible](const ActionContext& ctx)
    {
        return !visible(ctx);
    }, "lost away from home");
    AddTransition(State::Alert, State::Chase, [stop = desc.stopRange](const ActionContext& ctx)
    {
        return ctx.elapsedTime >= ctx.duration && ctx.TargetDistance() > stop;
    }, "alert elapsed");
    AddTransition(State::Chase, State::Return, [inTerritory](const ActionContext& ctx)
    {
        return !inTerritory(ctx);
    }, "lost or outside");
    AddTransition(State::Chase, State::Alert, [stop = desc.stopRange](const ActionContext& ctx)
    {
        return ctx.TargetDistance() <= stop;
    }, "in range");
    AddTransition(State::Return, State::Idle, atHome, "home");
}

} // namespace toy::kit
