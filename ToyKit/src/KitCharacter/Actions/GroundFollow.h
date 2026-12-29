#pragma once
#include "GroundPath.h"
#include "ActionTarget.h"
#include "KitGameplay/MovementUtil.h"
#include <deque>
#include <queue>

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
        // 物理の押し戻し後の実移動で判定する。迂回中にリーダーから離れてもよい。
        mStall = mRequested && body.IsMovable() && GetDistanceXZ(body, mPrevious) < .01f ? mStall + dt : 0.f;
        mRequested = false;
        mRetry = std::max(0.f, mRetry - dt);
        mPrevious = body.GetPosition();
        if (mTrail.empty() || (goal - mTrail.back()).LengthSq() >= .64f)
        {
            if (!mTrail.empty())
            {
                auto forward = goal - mTrail.back();
                forward.y = 0;
                if (forward.LengthSq() > .1f)
                {
                    forward.Normalize();
                    mForward = forward;
                }
            }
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
            const auto start = GroundPath::Position(body);
            mBlocked = !CanApproach(GroundPath(body), start);
            if (!mBlocked && !mDetour)
            {
                mWaypoint.reset();
                mSteps.clear();
            }
        }
        return mBlocked || mDetour;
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
        if (mStall >= .5f)
        {
            mStall = 0;
            mWaypoint.reset();
            mSteps.clear();
            mTrail.clear();
            mDetour = true;
        }
        if (mWaypoint && GetDistanceXZ(body, *mWaypoint) < .2f)
        {
            mWaypoint.reset();
            if (mSteps.empty())
            {
                mDetour = false;
                mRefresh = 0;
            }
        }
        if ((mBlocked || mDetour) && !mWaypoint && mSteps.empty() && mRetry <= 0)
        {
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
            if (!mWaypoint)
            {
                mSteps = Search(path, start);
                mRetry = .5f;
                mDetour = !mSteps.empty();
            }
        }
        if (!mWaypoint && !mSteps.empty())
        {
            mWaypoint = mSteps.front();
            mSteps.pop_front();
        }
        if ((mBlocked || mDetour) && !mWaypoint)
        {
            body.PlayAnimation(mIdle);
            return true;
        }
        auto goal = mWaypoint.value_or(mGoal);
        float stop = mWaypoint ? .05f : std::max(0.f, r.offset.stopDistance);
        if (!mWaypoint && mForward && stop > std::abs(mSide) &&
            Vector3::Dot(*mForward, DirectionTowardPointXZ(body, mGoal)) > .6f)
        {
            // 最新の移動方向を使い、リーダーのその場回転では位置を変えない。
            const auto right = Vector3(mForward->z, 0, -mForward->x);
            auto center = mGoal - *mForward * std::sqrt(stop * stop - mSide * mSide);
            auto slot = center + right * mSide;
            if (path.HasWidth(center, right, 2.f * std::abs(mSide)) &&
                path.Trace(start, slot) && std::abs(slot.y - mGoal.y) <= stop &&
                path.Connects(slot, mGoal))
            {
                goal = slot;
                stop = 0;
            }
        }
        const float speed = r.State().followSpeed;
        const float step = std::min(speed * r.dt, std::max(0.f, GetDistanceXZ(body, goal) - stop));
        const auto direction = DirectionTowardPointXZ(body, goal);
        if (stop > 0 && path.WaitingBehind(*r.leader, direction, step))
        {
            body.PlayAnimation(mIdle);
            return true;
        }
        auto next = start + direction * step;
        if (step <= 0 || !path.Trace(start, next))
        {
            mRefresh = 0;
            mWaypoint.reset();
            mSteps.clear();
            mDetour = false;
            body.PlayAnimation(mIdle);
            return true;
        }
        mRequested = true;
        FaceTowardPointXZ(body, goal);
        MoveTowardPointXZ(body, goal, speed, r.dt, stop);
        body.PlayAnimation(mWalk);
        return true;
    }

private:
    bool CanApproach(const GroundPath& path, const Vector3& start) const
    {
        const auto delta = Vector3(mGoal.x - start.x, 0, mGoal.z - start.z);
        const float length = delta.Length();
        // 遠くのワープ先まで一度に走査せず、直近の区間から進める。
        if (length > 24.f)
        {
            auto next = start + delta * (12.f / length);
            return path.Trace(start, next);
        }
        return path.Connects(start, mGoal);
    }

    // 通過履歴のない配置や袋小路だけ近傍を探索する。四方向に限定して角抜けを防ぐ。
    std::deque<Vector3> Search(const GroundPath& path, const Vector3& start) const
    {
        struct Node
        {
            Vector3 point{};
            int parent{-1};
            int depth{};
        };
        constexpr int kRange = 6;
        constexpr int kWidth = 2 * kRange + 1;
        constexpr int kLimit = 48;
        constexpr float kCell = 2.f;
        using Candidate = std::pair<float, int>;
        std::priority_queue<Candidate, std::vector<Candidate>, std::greater<>> open;
        std::vector<Node> nodes{{start}};
        bool visited[kWidth][kWidth]{};
        visited[kRange][kRange] = true;
        open.emplace(0.f, 0);
        for (int count = 0; count < kLimit && !open.empty(); ++count)
        {
            const int index = open.top().second;
            open.pop();
            const auto node = nodes[index];
            if (index && CanApproach(path, node.point))
            {
                std::deque<Vector3> result;
                for (int i = index; i > 0; i = nodes[i].parent)
                {
                    result.push_front(nodes[i].point);
                }
                return result;
            }
            for (const auto& delta : {Vector3(kCell, 0, 0), Vector3(-kCell, 0, 0),
                                      Vector3(0, 0, kCell), Vector3(0, 0, -kCell)})
            {
                auto point = node.point + delta;
                const int x = kRange + static_cast<int>(std::round((point.x - start.x) / kCell));
                const int z = kRange + static_cast<int>(std::round((point.z - start.z) / kCell));
                if (x < 0 || x >= kWidth || z < 0 || z >= kWidth || visited[x][z] ||
                    !path.Trace(node.point, point))
                {
                    continue;
                }
                visited[x][z] = true;
                const float cost = (node.depth + 1) * kCell + (point - mGoal).Length();
                open.emplace(cost, static_cast<int>(nodes.size()));
                nodes.push_back({point, index, node.depth + 1});
            }
        }
        return {};
    }

    void Clear()
    {
        mSteps.clear();
        mForward.reset();
        mStall = 0;
        mRetry = 0;
        mRequested = false;
        mDetour = false;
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
    std::deque<Vector3> mSteps;
    std::optional<Vector3> mForward;
    bool mRequested{}, mDetour{};
    float mRetry{}, mStall{};
    bool mBlocked{};
    float mRefresh{};
};

} // namespace toy::kit::runtime
