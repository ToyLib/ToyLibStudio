#include "ActionFactories.h"

namespace toy::kit::runtime {

ActionSpec MakeIdleAction(int idle)
{
    return {"ToyKit.Idle", "待機モーションを再生する",
        [idle](Character& actor, const ActionRequest&) {
            actor.PlayAnimation(idle);
            return true;
        }};
}

} // namespace toy::kit::runtime
