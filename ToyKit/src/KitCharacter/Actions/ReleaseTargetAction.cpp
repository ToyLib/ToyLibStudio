#include "ActionFactories.h"

namespace toy::kit::runtime {

ActionSpec MakeReleaseTargetAction()
{
    ActionSpec release{"ToyKit.ReleaseTarget", "ロックを解除する",
        [](Character& body, const ActionRequest&) {
            body.ReleaseTarget();
            return true;
        }, true};
    release.allowWhileBusy = true;
    release.allowDuringHitStop = true;
    return release;
}

} // namespace toy::kit::runtime
