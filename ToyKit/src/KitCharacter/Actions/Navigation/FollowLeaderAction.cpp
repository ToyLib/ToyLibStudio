#include "../ActionFactories.h"
#include "../Targeting/ActionTarget.h"
#include "../Movement/FlightSpeed.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {

ActionSpec MakeFollowLeaderAction(const CharacterDesc& data)
{
    const auto motions = data.ResolveMotions();
    const int walk = motions.chase;
    const int glide = data.flight ? motions.glide : walk;
    return {"FollowLeader", "リーダーの停止距離まで走る",
        [walk, glide, flight = data.flight, stop = character::CompanionDesc{}.stopDistance](Character& body, const ActionRequest& r) {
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
            const auto* gravity = body.Gravity();
            const bool flying = flight && gravity && gravity->IsAltitudeControlled();
            float speed = r.State().followSpeed;
            if (flying)
            {
                speed = FlightSpeed(body, *flight, DirectionTowardPointXZ(body, goal), speed);
            }
            MoveTowardPointXZ(body, goal, speed, r.dt, limit);
            body.PlayAnimation(flying ? glide : walk);
            return true;
        }, false, false, {}, false, {{"Movement"}}};
}

} // namespace toy::kit::runtime
