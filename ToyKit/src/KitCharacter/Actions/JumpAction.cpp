#include "ActionFactories.h"

namespace toy::kit::runtime {

ActionSpec MakeJumpAction(const ResolvedMotions& motions)
{
    return {"ToyKit.Jump", "ジャンプする",
        [motions](Character& actor, const ActionRequest&) {
            if (!actor.IsGrounded() || actor.GetVerticalVelocity() != 0.f || actor.IsPlayingAnimationOnce())
            {
                return false;
            }
            actor.Jump();
            actor.PlayAnimation(motions.jump);
            return true;
        }, true, false, {}, false, {{"Movement"}}};
}

} // namespace toy::kit::runtime
