#include "ActionFactories.h"

namespace toy::kit::runtime {

ActionSpec MakeWalkToOffsetAction(const CharacterDesc& data)
{
    const int idle = data.role == CharacterRole::Player ? data.ResolvePlayerMotions().idle : data.motions.idle;
    const int walk = data.role == CharacterRole::Player ? data.ResolvePlayerMotions().run : data.motions.wander;
    return {"ToyKit.WalkToOffset", "配置位置からの相対座標へ歩く (Tick)",
        [walk, idle](Character& actor, const ActionRequest& r) {
            const auto& p = r.offset;
            if (!(r.dt > 0 && p.speed > 0) || !std::isfinite(p.x) || !std::isfinite(p.z) ||
                !std::isfinite(p.speed) || actor.IsPlayingAnimationOnce())
            {
                return false;
            }
            const bool arrived = actor.WalkToward(r.home + Vector3(p.x, 0, p.z), p.speed, r.dt);
            actor.PlayAnimation(arrived ? idle : walk);
            return true;
        }, false, false, {}, true, {{"Movement"}}};
}

} // namespace toy::kit::runtime
