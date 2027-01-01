#include "ActionFactories.h"
#include "ActionTarget.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {

ActionSpec MakeRetreatAction(const CharacterDesc& data)
{
    const auto clips = data.ResolveMotions();
    return {"ToyKit.Retreat", "戦闘対象から離脱する",
        [clips](Character& body, const ActionRequest& r) {
            if (!ValidActionTarget(r.target) || r.dt <= 0)
            {
                return false;
            }
            const bool moving = FleeFromPointXZ(body, r.target->GetPosition(), r.State().combat.retreatSpeed, r.dt);
            body.PlayAnimation(moving ? clips.retreat : clips.idle);
            return true;
        }, false, false, {}, false, {{"Movement"}}};
}

} // namespace toy::kit::runtime
