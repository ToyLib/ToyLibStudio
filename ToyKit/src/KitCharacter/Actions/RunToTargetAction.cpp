#include "ActionFactories.h"
#include "ActionTarget.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {

ActionSpec MakeRunToTargetAction(const CharacterDesc& data)
{
    const int idle = data.role == CharacterRole::Player ? data.ResolvePlayerMotions().idle : data.motions.idle;
    const int run = data.role == CharacterRole::Player ? data.ResolvePlayerMotions().run : data.motions.chase;
    return {"ToyKit.RunToTarget", "指定した停止距離まで対象に向かって走る",
        [run, idle](Character& body, const ActionRequest& r) {
            const float speed = r.offset.speed, stop = r.offset.stopDistance == -1 ? 2.f : r.offset.stopDistance;
            if (!ValidActionTarget(r.target) || !(r.dt > 0) || !std::isfinite(speed) || speed <= 0 ||
                !std::isfinite(stop) || stop < 0)
            {
                return false;
            }
            const auto goal = r.target->GetPosition();
            FaceTowardPointXZ(body, goal);
            MoveTowardPointXZ(body, goal, speed, r.dt, stop);
            body.PlayAnimation(GetDistanceXZ(body, goal) <= stop ? idle : run);
            return true;
        }, false, false, {}, false, {{"Movement"}}};
}

} // namespace toy::kit::runtime
