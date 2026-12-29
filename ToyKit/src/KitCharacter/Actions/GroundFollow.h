#pragma once
#include "GroundPath.h"
#include "ActionTarget.h"
#include "KitGameplay/MovementUtil.h"
#include <deque>

namespace toy::kit::runtime {

// 個体ごとに保持し、戦闘から追従へ戻った直後もリーダーの通った道を使う。
class GroundFollow
{
public:
    GroundFollow(float side, int walk, int idle)
        : mSide(side), mWalk(walk), mIdle(idle) {}

    bool Observe(Character& body, const Prefab* leader, float dt)
    {
        const auto* actor = dynamic_cast<const Character*>(leader);
        if (!actor || !actor->IsGrounded())
        {
            Clear();
            return false;
        }
        const auto id = actor->GetTargetHandle().InstanceId();
        const auto goal = GroundPath::Position(*actor);
        if (id != mLeader || (goal - mGoal).LengthSq() > 16.f ||
            (body.GetPosition() - mPrevious).LengthSq() > 16.f)
        {
            Clear();
            mLeader = id;
        }
        mGoal = goal;
        mPrevious = body.GetPosition();
        if (mTrail.empty() || (goal - mTrail.back()).LengthSq() >= .64f)
        {
            mTrail.push_back(goal);
            if (mTrail.size() > 64)
            {
                mTrail.pop_front();
            }
        }
        mRefresh -= dt;
        if (body.IsGrounded() && (mRefresh <= 0 || (goal - mChecked).LengthSq() > 1.f))
        {
            mChecked = goal;
            mRefresh = .15f;
            mBlocked = !GroundPath(body).Connects(GroundPath::Position(body), goal);
            if (!mBlocked)
            {
                mWaypoint.reset();
            }
        }
        return mBlocked;
    }

    bool Move(Character& body, const ActionRequest& r)
    {
        if (!ValidActionTarget(r.leader) || r.dt <= 0)
        {
            return false;
        }
        if (!mLeader || !body.IsGrounded())
        {
            body.PlayAnimation(mIdle);
            return true;
        }
        GroundPath path(body);
        const auto start = GroundPath::Position(body);
        if (mBlocked && (!mWaypoint || GetDistanceXZ(body, *mWaypoint) < .2f))
        {
            mWaypoint.reset();
            // 最も新しい到達可能点を選ぶ。通過済みの履歴には戻らない。
            for (size_t i = mTrail.size(); i > 0; --i)
            {
                if (GetDistanceXZ(body, mTrail[i - 1]) > .2f && path.Connects(start, mTrail[i - 1]))
                {
                    mWaypoint = mTrail[i - 1];
                    mTrail.erase(mTrail.begin(), mTrail.begin() + i);
                    break;
                }
            }
        }
        if (mBlocked && !mWaypoint)
        {
            body.PlayAnimation(mIdle);
            return true;
        }
        const auto goal = mWaypoint.value_or(mGoal);
        const float stop = mWaypoint ? .05f : std::max(0.f, r.offset.stopDistance);
        const float speed = r.State().followSpeed;
        const float step = std::min(speed * r.dt, std::max(0.f, GetDistanceXZ(body, goal) - stop));
        auto next = start + DirectionTowardPointXZ(body, goal) * step;
        if (step <= 0 || !path.Trace(start, next))
        {
            mRefresh = 0;
            mWaypoint.reset();
            body.PlayAnimation(mIdle);
            return true;
        }
        FaceTowardPointXZ(body, goal);
        MoveTowardPointXZ(body, goal, speed, r.dt, stop);
        body.PlayAnimation(mWalk);
        return true;
    }

private:
    void Clear()
    {
        mLeader = 0;
        mTrail.clear();
        mWaypoint.reset();
        mBlocked = false;
        mRefresh = 0;
    }

    float mSide{};
    int mWalk{}, mIdle{};
    uint64_t mLeader{};
    Vector3 mGoal{}, mChecked{}, mPrevious{};
    std::deque<Vector3> mTrail;
    std::optional<Vector3> mWaypoint;
    bool mBlocked{};
    float mRefresh{};
};

} // namespace toy::kit::runtime
