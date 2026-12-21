#include "KitBehavior/Presets/FollowBehavior.h"
#include "KitBehavior/Actions/ChaseAction.h"
#include "KitBehavior/Actions/IdleAction.h"
#include <stdexcept>

namespace toy::kit {

FollowBehavior::FollowBehavior(const FollowBehaviorDesc& desc)
    : CompositeBehavior(State::Idle, TargetSource::Leader)
{
    if (!(0 <= desc.stopDistance && desc.stopDistance < desc.startDistance &&
          desc.startDistance < desc.catchUpDistance && desc.stopDistance < desc.resumeDistance &&
          desc.resumeDistance < desc.catchUpDistance))
    {
        throw std::invalid_argument("FollowBehavior requires 0 <= stop < {start, resume} < catchUp");
    }

    AddAction(State::Idle, std::make_unique<IdleAction>(
        desc.idleAnim, desc.animBlendSec, IdleAction::Facing::Keep));
    const auto addMove = [&](State state, int clip, float speed)
    {
        auto action = std::make_unique<ChaseAction>(
            clip, std::nullopt, desc.animBlendSec, speed, desc.stopDistance);
        action->ClampToStopRange();
        AddAction(state, std::move(action));
    };
    addMove(State::Follow, desc.walkAnim, desc.walkSpeed);
    addMove(State::CatchUp, desc.runAnim, desc.runSpeed);

    const auto stopped = [stop = desc.stopDistance](const ActionContext& ctx)
    {
        return !ctx.target || ctx.TargetDistance() <= stop;
    };
    const auto far = [distance = desc.catchUpDistance](const ActionContext& ctx)
    {
        return ctx.target && ctx.TargetDistance() >= distance;
    };
    // 初めから遠ければ直接走る。走行中に一気に接近したら歩行を挟まず停止する。
    AddTransition(State::Idle, State::CatchUp, far, "far");
    AddTransition(State::Idle, State::Follow, [start = desc.startDistance](const ActionContext& ctx)
    {
        return ctx.target && ctx.TargetDistance() >= start;
    }, "separated");
    AddTransition(State::Follow, State::Idle, stopped, "stopped or lost");
    AddTransition(State::Follow, State::CatchUp, far, "far");
    AddTransition(State::CatchUp, State::Idle, stopped, "stopped or lost");
    AddTransition(State::CatchUp, State::Follow, [resume = desc.resumeDistance](const ActionContext& ctx)
    {
        return ctx.TargetDistance() <= resume;
    }, "caught up");
}

} // namespace toy::kit
