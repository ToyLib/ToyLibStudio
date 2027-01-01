#include "ActionFactories.h"

namespace toy::kit::runtime {

ActionSpec MakeReturnHomeAction(const CharacterDesc& data)
{
    const auto clips = data.ResolveMotions();
    return {"ToyKit.ReturnHome", "出現地点に戻る",
        [clips](Character& body, const ActionRequest& r) {
            if (r.dt <= 0)
            {
                return false;
            }
            body.PlayAnimation(body.WalkToward(r.home, 3.f, r.dt) ? clips.idle : clips.returnHome);
            return true;
        }, false, false, {}, false, {{"Movement"}}};
}

} // namespace toy::kit::runtime
