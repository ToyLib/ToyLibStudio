#include "ActionFactories.h"
#include "ActionTarget.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {

ActionSpec MakeAdjustDistanceAction(const CharacterDesc& data)
{
    const int idle = data.role == CharacterRole::Player ? data.ResolvePlayerMotions().idle : data.motions.idle;
    const int walk = data.role == CharacterRole::Player ? data.ResolvePlayerMotions().run : data.motions.wander;
    return {"ToyKit.AdjustDistance", "対象との距離を stopDistance まで調整する (speed 指定可)",
        [walk, idle](Character& actor, const ActionRequest& r) {
            const float speed = r.offset.speed;
            const float stop = r.offset.stopDistance == -1 ? 2.f : r.offset.stopDistance;
            if (!ValidActionTarget(r.target) || !(r.dt > 0) ||
                !std::isfinite(speed) || speed <= 0 || !std::isfinite(stop) || stop < 0)
            {
                return false;
            }
            const auto& goal = r.target->GetPosition();
            const float gap = stop - GetDistanceXZ(actor, goal);
            const float step = speed * r.dt;
            const auto away = DirectionAwayFromPointXZ(actor, goal);
            MoveByXZ(actor, away * std::clamp(gap, -step, step));
            FaceTowardPointXZ(actor, goal);
            actor.PlayAnimation(std::abs(gap) <= step ? idle : walk);
            return true;
        }, false, false, {}, false, {{"Movement"}}};
}

} // namespace toy::kit::runtime
