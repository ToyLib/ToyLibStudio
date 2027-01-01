#include "../ActionFactories.h"
#include "../Targeting/ActionTarget.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {

ActionSpec MakeFleeAction(const CharacterDesc& data)
{
    return {"Flee", "対象に背を向けて逃げる。Agent は逃走方向との角度差が60度以内で走り出す", [clip = data.ResolveMotions().flee]
        (Character& actor, const ActionRequest& r) {
            if (!ValidActionTarget(r.target) || r.dt <= 0)
            {
                return false;
            }
            if (FleeFromPointXZ(actor, r.target->GetPosition(), r.State().fleeSpeed, r.dt))
            {
                actor.PlayAnimation(clip);
            }
            return true;
        }, false, false, {}, false, {{"Movement"}}};
}

} // namespace toy::kit::runtime
