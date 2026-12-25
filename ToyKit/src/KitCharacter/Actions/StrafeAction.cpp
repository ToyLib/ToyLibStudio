#include "ActionFactories.h"
#include "ActionTarget.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {

ActionSpec MakeStrafeAction(const CharacterDesc& data)
{
    const int walk = data.role == CharacterRole::Player ? data.ResolvePlayerMotions().run : data.motions.wander;
    // NPC も遊びや観察で回り込めるようにする。戦闘用クリップがない役割では歩行を使う。
    const int strafe = data.role == CharacterRole::Enemy || data.role == CharacterRole::Companion
        ? data.motions.strafe : walk;
    return {"ToyKit.Strafe", "対象の周りを横移動する (x の符号が左右)",
        [strafe](Character& body, const ActionRequest& r) {
            if (!ValidActionTarget(r.target) || r.dt <= 0)
            {
                return false;
            }
            const auto center = r.target->GetPosition();
            const auto v = body.GetPosition() - center;
            const float radius = GetDistanceXZ(body, center);
            if (radius < .1f)
            {
                return false;
            }
            const float angle = (r.offset.x < 0 ? -1 : 1) * r.State().combat.strafeSpeed * r.dt / radius;
            const float c = std::cos(angle), s = std::sin(angle);
            const auto destination = center + Vector3(v.x * c - v.z * s, v.y, v.x * s + v.z * c);
            MoveByXZ(body, destination - body.GetPosition());
            FaceTowardPointXZ(body, center);
            body.PlayAnimation(strafe);
            return true;
        }, false, false, {}, true, {{"Movement"}}};
}

} // namespace toy::kit::runtime
