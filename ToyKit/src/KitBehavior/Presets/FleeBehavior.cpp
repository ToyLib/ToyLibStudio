#include "KitBehavior/Presets/FleeBehavior.h"
#include "KitBehavior/Actions/FleeAction.h"
#include "KitBehavior/Actions/IdleAction.h"
#include "KitBehavior/Actions/ObserveAction.h"

namespace toy::kit {

FleeBehavior::FleeBehavior(const FleeBehaviorDesc& desc)
    : CompositeBehavior(State::Idle)
{
    AddAction(State::Idle, std::make_unique<IdleAction>(
        desc.idleAnim, desc.animBlendSec, IdleAction::Facing::TowardTargetEvenIfClose));
    AddAction(State::Flee, std::make_unique<FleeAction>(
        desc.fleeAnim, desc.animBlendSec, desc.moveSpeed, desc.stopRange),
        desc.fleeDurationMin, desc.fleeDurationMax);

    const auto tooClose = [stop = desc.stopRange](const ActionContext& ctx)
    {
        return stop > 0.0f && ctx.TargetDistance() <= stop;
    };
    // 逃走中は対象に背を向けるので、見失いは視界ではなく距離で判断する。
    const auto lost = [range = desc.loseDistance](const ActionContext& ctx)
    {
        return !ctx.target || ctx.TargetDistance() > range;
    };
    AddTransition(State::Idle, State::Flee, [tooClose](const ActionContext& ctx)
    {
        return ctx.target && ctx.body.CanSee(*ctx.target) && !tooClose(ctx);
    }, "sight");
    AddTransition(State::Flee, State::Idle, [lost, tooClose](const ActionContext& ctx)
    {
        return lost(ctx) || tooClose(ctx);
    }, "stopped or lost");

    // 時間による振り返りを使わない場合、Idle と Flee だけで遷移が完結する。
    if (desc.fleeDurationMax <= 0.0f)
    {
        return;
    }

    AddAction(State::Observe, std::make_unique<ObserveAction>(desc.idleAnim, desc.animBlendSec, desc.loseDistance),
              desc.observeDurationMin, desc.observeDurationMax);
    AddTransition(State::Flee, State::Observe, [](const ActionContext& ctx)
    {
        return ctx.elapsedTime >= ctx.duration;
    }, "elapsed");
    AddTransition(State::Observe, State::Idle, lost, "lost");
    AddTransition(State::Observe, State::Flee, [tooClose, resume = desc.resumeFleeDistance](const ActionContext& ctx)
    {
        return ctx.elapsedTime >= ctx.duration && ctx.TargetDistance() <= resume && !tooClose(ctx);
    }, "approached");
}

} // namespace toy::kit
