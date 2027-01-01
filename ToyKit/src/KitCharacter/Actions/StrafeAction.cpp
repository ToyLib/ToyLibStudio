#include "ActionFactories.h"
#include "ActionTarget.h"
#include "FlightSpeed.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {

ActionSpec MakeStrafeAction(const CharacterDesc& data, bool glide)
{
    const auto motions = data.ResolveMotions();
    const int walk = data.role == CharacterRole::Player ? motions.run : motions.wander;
    // NPC も遊びや観察で回り込めるようにする。戦闘用クリップがない役割では歩行を使う。
    const int strafe = data.role == CharacterRole::Enemy || data.role == CharacterRole::Companion
        ? motions.strafe : walk;
    return {"ToyKit.Strafe", "対象の周りを横移動する (x の符号が左右)",
        [strafe, flight = glide ? data.flight : std::nullopt](Character& body, const ActionRequest& r)
        {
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
            const float side = r.offset.x < 0 ? -1.f : 1.f;
            float speed = r.State().combat.strafeSpeed;
            if (flight)
            {
                // 円の接線方向で勾配を求め、半径を保ったまま回転角を抑える。
                const auto tangent = Vector3(-v.z, 0, v.x) * (side / radius);
                speed = FlightSpeed(body, *flight, tangent, speed);
            }
            const float angle = side * speed * r.dt / radius;
            const float c = std::cos(angle), s = std::sin(angle);
            const auto destination = center + Vector3(v.x * c - v.z * s, v.y, v.x * s + v.z * c);
            MoveByXZ(body, destination - body.GetPosition());
            FaceTowardPointXZ(body, center);
            body.PlayAnimation(strafe);
            return true;
        }, false, false, {}, true, {{"Movement"}}};
}

} // namespace toy::kit::runtime
