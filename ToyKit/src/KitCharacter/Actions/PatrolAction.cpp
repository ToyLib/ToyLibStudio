#include "KitCharacter/Behavior/PatrolRoute.h"
#include "ActionFactories.h"

namespace toy::kit::runtime {

ActionSpec MakePatrolAction()
{
    return {"ToyKit.Patrol", "配置した経路を巡回する", {}, false, false, "Patrol"};
}

} // namespace toy::kit::runtime

namespace toy::kit {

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
