#include "ActionFactories.h"
#include "Input/InputSystem.h"

namespace toy::kit::runtime {

ActionSpec MakeMoveAction(const PlayerMotions& motions)
{
    return {"ToyKit.Move", "入力で移動する",
        [motions](Character& actor, const ActionRequest& request) {
            if (!request.input || actor.IsPlayingAnimationOnce())
            {
                return false;
            }
            actor.ApplyMovementInput(*request.input);
            actor.PlayAnimation(actor.GetVerticalVelocity() != 0.f ? motions.jump :
                            actor.IsMoving() ? (actor.IsTargetLocked() ? motions.lockOnMove : motions.run) : motions.idle);
            return true;
        }, true, true, {}, false, {{"Movement"}}};
}

} // namespace toy::kit::runtime
