#include "ActionFactories.h"
#include "Input/InputSystem.h"
#include "KitCharacter/Control/PlayerControls.h"

namespace toy::kit::runtime {

ActionSpec MakeMoveAction(const ResolvedMotions& motions)
{
    return {"ToyKit.Move", "入力で移動する",
        [motions](Character& actor, const ActionRequest& request) {
            if (!request.input || actor.IsPlayingAnimationOnce())
            {
                return false;
            }
            actor.ApplyMovementInput(*request.input);
            character::PlayPlayerMovement(actor, motions, [] { return false; });
            return true;
        }, true, true, {}, false, {{"Movement"}}};
}

} // namespace toy::kit::runtime
