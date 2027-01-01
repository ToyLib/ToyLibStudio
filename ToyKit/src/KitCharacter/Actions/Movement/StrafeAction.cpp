#include "../ActionFactories.h"
#include "../Targeting/ActionTarget.h"
#include "FlightSpeed.h"
#include "../Navigation/GroundPath.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {

namespace {
Vector3 OrbitPoint(const Vector3& center, const Vector3& v, float angle)
{
    const float c = std::cos(angle), s = std::sin(angle);
    return center + Vector3(v.x * c - v.z * s, v.y, v.x * s + v.z * c);
}

class OrbitAction final : public ActionInstance
{
public:
    OrbitAction(int clip, int idle) : mClip(clip), mIdle(idle)
    {
    }

    bool TryStart(Character& body, const ActionRequest& request) override
    {
        mOptions = request.orbit;
        if (!ValidActionTarget(request.target) || request.target == &body || !body.IsGrounded() ||
            !body.GetBodyCollider() || !std::isfinite(mOptions.duration) || mOptions.duration <= 0 ||
            !std::isfinite(mOptions.speed) || mOptions.speed <= 0 || !std::isfinite(mOptions.radius) ||
            (mOptions.radius != 0 && mOptions.radius < .1f) || (mOptions.side != 1 && mOptions.side != -1))
        {
            return false;
        }
        mTarget = request.target->GetTargetHandle();
        return GetDistanceXZ(body, request.target->GetPosition()) >= .1f;
    }

    ActionStatus Update(Character& body, float dt) override
    {
        const auto* target = mTarget.Resolve();
        if (!ValidActionTarget(target) || !body.IsGrounded() || !body.IsMovable())
        {
            return ActionStatus::Cancelled;
        }
        const auto center = target->GetPosition();
        const float radius = GetDistanceXZ(body, center);
        if (radius < .1f)
        {
            return ActionStatus::Failed;
        }
        const float seconds = std::min(dt, mOptions.duration);
        const float step = mOptions.speed * seconds;
        auto offset = body.GetPosition() - center;
        const float correction = mOptions.radius > 0 ? std::clamp(mOptions.radius - radius, -step, step) : 0.f;
        offset.y = 0;
        offset = offset * ((radius + correction) / radius);
        const float angle = std::sqrt(std::max(0.f, step * step - correction * correction)) / radius;
        const auto from = GroundPath::Position(body);
        const GroundPath path(body);
        for (int attempt = 0; attempt < (mOptions.reverse ? 2 : 1); ++attempt)
        {
            auto next = OrbitPoint(center, offset, mOptions.side * angle);
            next.y = from.y;
            if (path.Trace(from, next))
            {
                MoveByXZ(body, next - from);
                FaceTowardPointXZ(body, center);
                body.PlayAnimation(mClip);
                mMoving = true;
                mOptions.duration -= seconds;
                return mOptions.duration <= 0 ? ActionStatus::Completed : ActionStatus::Running;
            }
            mOptions.side = -mOptions.side;
        }
        return ActionStatus::Failed;
    }

    std::string Finish(Character& body, const ActionRun&) noexcept override
    {
        const auto* player = body.MotionPlayer();
        if (mMoving && body.IsActive() && body.IsMovable() && !body.IsDefeated() &&
            !body.IsDodging() && !body.IsGuarding() && player && player->IsLooping() && player->CurrentClip() == mClip)
        {
            body.PlayAnimation(mIdle);
        }
        return {};
    }

private:
    int mClip{}, mIdle{};
    OrbitRequest mOptions{};
    TargetHandle mTarget{};
    bool mMoving{};
};
} // namespace

ActionSpec MakeOrbitAction(const CharacterDesc& data)
{
    const auto motions = data.ResolveMotions();
    const int clip = data.role == CharacterRole::Player ? motions.run :
        data.role == CharacterRole::NPC ? motions.wander : motions.strafe;
    ActionSpec spec{"Orbit", "対象の周りを指定時間だけ移動する", {}};
    spec.argument = ActionArgument::Orbit;
    spec.policy = {{"Movement"}, 0, true, false, true};
    spec.create = [clip, idle = motions.idle] { return std::make_unique<OrbitAction>(clip, idle); };
    return spec;
}

ActionSpec MakeStrafeAction(const CharacterDesc& data, bool glide)
{
    const auto motions = data.ResolveMotions();
    const int walk = data.role == CharacterRole::Player ? motions.run : motions.wander;
    // NPC も遊びや観察で回り込めるようにする。戦闘用クリップがない役割では歩行を使う。
    const int strafe = data.role == CharacterRole::Enemy || data.role == CharacterRole::Companion
        ? motions.strafe : walk;
    return {"Strafe", "対象の周りを横移動する (x の符号が左右)",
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
            const auto destination = OrbitPoint(center, v, side * speed * r.dt / radius);
            MoveByXZ(body, destination - body.GetPosition());
            FaceTowardPointXZ(body, center);
            body.PlayAnimation(strafe);
            return true;
        }, false, false, {}, true, {{"Movement"}}};
}

} // namespace toy::kit::runtime
