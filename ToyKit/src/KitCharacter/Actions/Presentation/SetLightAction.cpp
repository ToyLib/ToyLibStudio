#include "../ActionFactories.h"

namespace toy::kit::runtime {

ActionSpec MakeSetLightAction()
{
    ActionSpec setLight{"SetLight", "指定したキャラクターライトを点灯・消灯する",
        [](Character& actor, const ActionRequest& r) {
            return r.light && actor.SetLightEnabled(r.light->name, r.light->enabled);
        }};
    setLight.argument = ActionArgument::Light;
    setLight.allowWhileBusy = true;
    setLight.allowDuringHitStop = true;
    return setLight;
}

} // namespace toy::kit::runtime
