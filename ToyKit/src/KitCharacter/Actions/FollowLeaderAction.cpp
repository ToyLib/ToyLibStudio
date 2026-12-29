#include "ActionFactories.h"
#include "ActionTarget.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {

ActionSpec MakeFollowLeaderAction(const CharacterDesc& data)
{
    const int walk = data.motions.chase;
    const int glide = data.flight ? data.motions.custom.at("glide") : walk;
    return {"ToyKit.FollowLeader", "リーダーの停止距離まで走る",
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
            if (flying && gravity->HasGroundPose())
            {
                // 斜面に沿った高低差を1フレームの昇降量に収め、補正待ちの停止を防ぐ。
                const auto normal = gravity->GetGroundNormal();
                const float rise = -Vector3::Dot(normal, DirectionTowardPointXZ(body, goal));
                if (std::abs(rise) > .001f && normal.y > 0.f)
                {
                    const float vertical = rise > 0 ? flight->riseSpeed : flight->fallSpeed;
                    // サブステップの端数や足位置の変化を吸収する余裕を残す。
                    constexpr float kTrackingRatio = .95f;
                    speed = std::min(speed, kTrackingRatio * vertical * normal.y / std::abs(rise));
                }
            }
            MoveTowardPointXZ(body, goal, speed, r.dt, limit);
            body.PlayAnimation(flying ? glide : walk);
            return true;
        }, false, false, {}, false, {{"Movement"}}};
}

} // namespace toy::kit::runtime
