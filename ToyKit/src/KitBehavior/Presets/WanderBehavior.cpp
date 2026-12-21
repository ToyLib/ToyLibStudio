#include "KitBehavior/Presets/WanderBehavior.h"
#include "KitBehavior/Actions/IdleAction.h"
#include "KitBehavior/Actions/WanderAction.h"

namespace toy::kit {

WanderBehavior::WanderBehavior(const WanderBehaviorDesc& desc)
    : CompositeBehavior(State::Idle)
{
    AddAction(State::Idle, std::make_unique<IdleAction>(
        desc.idleAnim, desc.animBlendSec, IdleAction::Facing::Keep),
        desc.idleDurationMin, desc.idleDurationMax);
    AddAction(State::Wander, std::make_unique<WanderAction>(
        desc.walkAnim, desc.animBlendSec, desc.radius),
        desc.walkDurationMin, desc.walkDurationMax);

    const auto elapsed = [](const ActionContext& ctx) { return ctx.elapsedTime >= ctx.duration; };
    AddTransition(State::Idle, State::Wander, elapsed, "elapsed");
    AddTransition(State::Wander, State::Idle, elapsed, "elapsed");
}

} // namespace toy::kit
