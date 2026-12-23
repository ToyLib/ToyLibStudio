#include "KitCharacter/PatrolRoute.h"
#include "KitScene/SceneLayoutDesc.h"
#include "KitPrefab/Prefab.h"
#include <cmath>
#include <stdexcept>
#include <utility>

namespace toy::kit {

PatrolRoute::PatrolRoute(const SceneLayoutDesc& scene, const std::string& group, MoveTo moveTo,
                               int walkClip, int idleClip)
    : mMoveTo(std::move(moveTo)), mWalkClip(walkClip), mIdleClip(idleClip)
{
    // 生成時に座標と待ち時間をコピーする。巡回中はレイアウトへの参照を持たない。
    for (const auto& marker : scene.Markers().Group(group))
    {
        mPoints.push_back({marker.position, marker.wait});
    }
    if (mPoints.size() < MarkerView::MinPatrolPoints || !mMoveTo)
    {
        throw std::invalid_argument("invalid patrol group or movement: " + group);
    }
}

void PatrolRoute::Advance(Prefab& body, float dt)
{
    if (!std::isfinite(dt) || dt <= 0)
    {
        return;
    }
    if (Waiting())
    {
        // 待機が終わるフレームでは、余った時間だけ次の地点へ移動する。
        const float spent = std::min(dt, mWait);
        mWait -= spent;
        dt -= spent;
        if (dt <= 0)
        {
            return;
        }
    }
    if (mMoveTo(body, Destination(), dt))
    {
        mWait = mPoints[mIndex].wait;
        mIndex = (mIndex + 1) % mPoints.size();
    }
    const int clip = Waiting() ? mIdleClip : mWalkClip;
    if (clip >= 0)
    {
        body.PlayAnimation(clip);
    }
}

runtime::ActionHandler MakePatrolAction(const SceneLayoutDesc& scene, const std::string& group,
                                        float speed, int walkClip, int idleClip)
{
    PatrolRoute route(scene, group, [speed](Prefab& body, const Vector3& goal, float dt) {
        return static_cast<Character&>(body).WalkToward(goal, speed, dt);
    }, walkClip, idleClip);
    return [route = std::move(route)](Character& body, const runtime::ActionRequest& request) mutable {
        route.Advance(body, request.dt);
        return true;
    };
}

} // namespace toy::kit
