#include "ActionFactories.h"

namespace toy::kit::runtime {

ActionSpec MakeLockTargetAction()
{
    return {"ToyKit.LockTarget", "候補から対象をロックする",
        [](Character& body, const ActionRequest&) {
            return body.TryLockOnTarget();
        }, true};
}

} // namespace toy::kit::runtime
