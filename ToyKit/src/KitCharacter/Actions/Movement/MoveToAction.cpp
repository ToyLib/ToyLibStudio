#include "../ActionFactories.h"
#include "../Navigation/GroundPath.h"
#include "../Targeting/ActionTarget.h"

namespace toy::kit::runtime {
namespace {

class MoveToAction final : public ActionInstance
{
public:
    MoveToAction(int walk, int idle, bool tracking) : mWalk(walk), mIdle(idle), mTracking(tracking)
    {
    }

    bool TryStart(Character& body, const ActionRequest& request) override
    {
        if ((!mTracking && !request.moveTo) || !body.IsGrounded() || !body.GetBodyCollider() ||
            !body.IsMovable() || body.IsPlayingAnimationOnce())
        {
            return false;
        }
        auto goal = request.moveTo.value_or(MoveToRequest{});
        if (mTracking)
        {
            if (!ValidActionTarget(request.target) || request.target == &body ||
                !std::isnan(goal.x) || !std::isnan(goal.z))
            {
                return false;
            }
            mTarget = request.target->GetTargetHandle();
            goal.x = request.target->GetPosition().x;
            goal.z = request.target->GetPosition().z;
        }
        if (!std::isfinite(goal.x) || !std::isfinite(goal.z) ||
            !std::isfinite(goal.speed) || goal.speed <= 0.f ||
            !std::isfinite(goal.stopDistance) || goal.stopDistance < .05f ||
            !std::isfinite(goal.timeout) || goal.timeout <= 0.f)
        {
            return false;
        }
        mGoal = goal;
        mDestination = Vector3(goal.x, 0, goal.z);
        mBest = GetDistanceXZ(body, mDestination);
        return std::isfinite(mBest);
    }

    ActionStatus Update(Character& body, float dt) override
    {
        bool reachable = true;
        if (mTracking)
        {
            const auto* target = mTarget.Resolve();
            if (!ValidActionTarget(target))
            {
                mReason = "target lost";
                return ActionStatus::Cancelled;
            }
            mDestination = target->GetPosition();
            reachable = std::abs(mDestination.y - body.GetPosition().y) <= 1.f;
        }
        const float distance = GetDistanceXZ(body, mDestination);
        const auto before = body.GetPosition();
        if (reachable && distance <= mGoal.stopDistance + kTolerance)
        {
            return Arrive();
        }
        const float seconds = std::min(dt, mGoal.timeout - mElapsed);
        mElapsed += seconds;
        if (distance > mGoal.stopDistance && body.IsGrounded() && body.IsMovable() && !body.IsPlayingAnimationOnce())
        {
            const float step = std::min(distance - mGoal.stopDistance, mGoal.speed * seconds);
            const auto from = GroundPath::Position(body);
            auto next = from + DirectionTowardPointXZ(body, mDestination) * step;
            // 支持面が不明な間は進まず、足元の情報が揃うのを待つ。
            if (GroundPath(body).Trace(from, next))
            {
                body.WalkToward(mDestination, mGoal.speed, step / mGoal.speed);
                if (!mWalking)
                {
                    body.PlayAnimation(mWalk);
                    mWalking = true;
                }
            }
        }
        const float remaining = GetDistanceXZ(body, mDestination);
        if (reachable && remaining <= mGoal.stopDistance + kTolerance)
        {
            return Arrive();
        }
        if (mElapsed >= mGoal.timeout)
        {
            mReason = "timeout";
            return ActionStatus::Failed;
        }
        // 最も近づいた地点からの累積改善で判定し、壁際の往復を進捗に数えない。
        if (mTracking ? GetDistanceXZ(body, before) > kTolerance :
                        mBest - remaining >= std::min(.01f, mGoal.speed * .1f))
        {
            mBest = remaining;
            mStalled = 0.f;
        }
        else
        {
            mStalled += seconds;
            if (mStalled >= .75f)
            {
                mReason = "blocked";
                return ActionStatus::Failed;
            }
        }
        return ActionStatus::Running;
    }

    const char* EndReason() const noexcept override { return mReason; }

    std::string Finish(Character& body, const ActionRun&) noexcept override
    {
        const auto* player = body.MotionPlayer();
        if (mWalking && !body.IsDodging() && !body.IsGuarding() && player && player->CurrentClip() == mWalk && player->IsLooping() &&
            body.IsActive() && body.IsMovable() && !body.IsDefeated())
        {
            body.PlayAnimation(mIdle);
        }
        return {};
    }

private:
    ActionStatus Arrive()
    {
        mReason = "arrived";
        return ActionStatus::Completed;
    }

    static constexpr float kTolerance{.0001f};
    int mWalk{}, mIdle{};
    bool mTracking{};
    TargetHandle mTarget{};
    MoveToRequest mGoal{};
    Vector3 mDestination{};
    float mElapsed{}, mBest{}, mStalled{};
    bool mWalking{};
    const char* mReason{};
};

} // namespace

ActionSpec MakeMoveToAction(const CharacterDesc& data, bool tracking)
{
    const auto clips = data.ResolveMotions();
    const int walk = data.role == CharacterRole::Player ? clips.run : clips.wander;
    ActionSpec spec{"MoveTo", "指定したワールド座標の到着半径まで歩く", {}};
    if (tracking)
    {
        spec.id = "MoveToTarget";
        spec.description = "移動する対象の停止距離まで歩く";
    }
    spec.argument = tracking ? ActionArgument::MoveToTarget : ActionArgument::MoveTo;
    spec.policy = {{"Movement"}, 0, true, false, true};
    spec.create = [walk, idle = clips.idle, tracking]
    {
        return std::make_unique<MoveToAction>(walk, idle, tracking);
    };
    return spec;
}

} // namespace toy::kit::runtime
