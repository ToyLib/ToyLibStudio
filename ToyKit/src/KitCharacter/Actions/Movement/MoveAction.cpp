#include "../ActionFactories.h"
#include "Input/InputSystem.h"
#include "KitCharacter/Control/PlayerControls.h"

namespace toy::kit::runtime {

ActionSpec MakeMoveAction(const ResolvedMotions& motions, const PlayerControlDesc& control)
{
    return {"Move", "入力で移動する",
        [motions, control](Character& actor, const ActionRequest& request) {
            if (!request.input || actor.IsPlayingAnimationOnce())
            {
                return false;
            }
            actor.ApplyMovementInput(*request.input);
            character::PlayPlayerMovement(actor, motions, control, [] { return false; });
            return true;
        }, true, true, {}, false, {{"Movement"}}};
}

} // namespace toy::kit::runtime
