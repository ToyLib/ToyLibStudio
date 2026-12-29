#include "ActionFactories.h"
#include "ActionTarget.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {

ActionSpec MakeFollowLeaderAction(const CharacterDesc& data)
{
    const int walk = data.motions.chase;
    const int glide = data.flight ? data.motions.custom.at("glide") : walk;
    return {"ToyKit.FollowLeader", "リーダーの停止距離まで走る",
        [walk, glide, stop = character::CompanionDesc{}.stopDistance](Character& body, const ActionRequest& r) {
            if (!ValidActionTarget(r.leader) || r.dt <= 0)
            {
                return false;
            }
            const auto& goal = r.leader->GetPosition();
            FaceTowardPointXZ(body, goal);
            const float distance = r.offset.stopDistance;
            if (!std::isfinite(distance) || (distance < 0 && distance != -1))
            {
                return false;
            }
            const float limit = distance < 0 ? stop : distance;
            MoveTowardPointXZ(body, goal, r.State().followSpeed, r.dt, limit);
            body.PlayAnimation(body.Gravity() && body.Gravity()->IsAltitudeControlled() ? glide : walk);
            return true;
        }, false, false, {}, false, {{"Movement"}}};
}

} // namespace toy::kit::runtime
