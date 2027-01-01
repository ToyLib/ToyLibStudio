#include "../ActionFactories.h"
#include "../Targeting/ActionTarget.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {

ActionSpec MakeAlertAction(const CharacterDesc& data)
{
    const auto clips = data.ResolveMotions();
    return {"Alert", "対象を警戒する",
        [clips](Character& body, const ActionRequest& r) {
            if (!ValidActionTarget(r.target))
            {
                return false;
            }
            FaceTowardPointXZ(body, r.target->GetPosition());
            body.PlayAnimation(clips.alert);
            return true;
        }};
}

} // namespace toy::kit::runtime
