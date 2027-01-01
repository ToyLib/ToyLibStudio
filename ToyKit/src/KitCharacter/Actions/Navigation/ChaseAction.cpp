#include "../ActionFactories.h"
#include "../Targeting/ActionTarget.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {

ActionSpec MakeChaseAction(const CharacterDesc& data)
{
    const auto clips = data.ResolveMotions();
    return {"Chase", "近接攻撃の間合いまで追う",
        [clips](Character& body, const ActionRequest& r) {
            if (!ValidActionTarget(r.target) || r.dt <= 0)
            {
                return false;
            }
            const auto& goal = r.target->GetPosition();
            const float reach = MeleeReachFor(body, *r.target, r.State().combat);
            MoveTowardPointXZ(body, goal, r.State().combat.moveSpeed, r.dt, reach);
            FaceTowardPointXZ(body, goal);
            body.PlayAnimation(GetDistanceXZ(body, goal) <= reach ? clips.idle : clips.chase);
            return true;
        }, false, false, {}, false, {{"Movement"}}};
}

} // namespace toy::kit::runtime
