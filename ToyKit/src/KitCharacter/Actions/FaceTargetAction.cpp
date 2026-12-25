#include "ActionFactories.h"
#include "ActionTarget.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {

ActionSpec MakeFaceTargetAction()
{
    return {"ToyKit.FaceTarget", "対象の方向を向く。Agent は turnSpeedDegPerSec に従って旋回を続ける",
        [](Character& actor, const ActionRequest& request) {
            if (!ValidActionTarget(request.target))
            {
                return false;
            }
            FaceTowardPointXZ(actor, request.target->GetPosition());
            return true;
        }};
}

} // namespace toy::kit::runtime
