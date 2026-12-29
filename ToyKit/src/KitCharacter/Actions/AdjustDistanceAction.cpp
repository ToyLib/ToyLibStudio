#include "ActionFactories.h"
#include "ActionTarget.h"
#include "FlightSpeed.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {

ActionSpec MakeAdjustDistanceAction(const CharacterDesc& data)
{
    const int idle = data.role == CharacterRole::Player ? data.ResolvePlayerMotions().idle : data.motions.idle;
    const int walk = data.role == CharacterRole::Player ? data.ResolvePlayerMotions().run : data.motions.wander;
    const int glide = data.flight ? data.motions.custom.at("glide") : walk;
    const int hover = data.flight ? data.motions.custom.at("hover") : idle;
    return {"ToyKit.AdjustDistance", "対象との距離を stopDistance まで調整する (speed 指定可)",
        [walk, idle, glide, hover, flight = data.flight](Character& actor, const ActionRequest& r)
        {
            const float speed = r.offset.speed;
            const float stop = r.offset.stopDistance == -1 ? 2.f : r.offset.stopDistance;
            if (!ValidActionTarget(r.target) || !(r.dt > 0) ||
                !std::isfinite(speed) || speed <= 0 || !std::isfinite(stop) || stop < 0)
            {
                return false;
            }
            const auto& goal = r.target->GetPosition();
            const float gap = stop - GetDistanceXZ(actor, goal);
            const auto away = DirectionAwayFromPointXZ(actor, goal);
            const bool flying = flight && actor.Gravity() && actor.Gravity()->AtAltitude();
            const float step = r.dt * (flying ? FlightSpeed(actor, *flight, gap > 0 ? away : away * -1.f, speed) : speed);
            MoveByXZ(actor, away * std::clamp(gap, -step, step));
            FaceTowardPointXZ(actor, goal);
            actor.PlayAnimation(std::abs(gap) <= step ? (flying ? hover : idle) : (flying ? glide : walk));
            return true;
        }, false, false, {}, false, {{"Movement"}}};
}

} // namespace toy::kit::runtime
