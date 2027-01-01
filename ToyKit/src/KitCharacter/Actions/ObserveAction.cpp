#include "ActionFactories.h"
#include "ActionTarget.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {

ActionSpec MakeObserveAction(const CharacterDesc& data)
{
    const auto clips = data.ResolveMotions();
    return {"ToyKit.Observe", "対象に向き直り様子を見る",
        [clips](Character& body, const ActionRequest& r) {
            if (!ValidActionTarget(r.target))
            {
                return false;
            }
            FaceTowardPointXZ(body, r.target->GetPosition());
            body.PlayAnimation(clips.combatObserve);
            return true;
        }};
}

} // namespace toy::kit::runtime
