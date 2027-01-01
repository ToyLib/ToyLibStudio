#pragma once
#include "KitWorld/Light/LocalLightDesc.h"
#include <vector>

namespace toy {
class Actor;
class PointLightComponent;
}

namespace toy::kit {

void ConfigureLocalLight(PointLightComponent& light, const LocalLightDesc& desc);

// Actor が所有する。再編集時には同じ枠の戻り値を渡し、種別変更時だけ交換する。
PointLightComponent* ApplyLocalLight(Actor& actor, const LocalLightDesc& desc,
                                    PointLightComponent* previous = nullptr);
void SyncLocalLights(Actor& actor, const std::vector<LocalLightDesc>& lights,
                     std::vector<PointLightComponent*>& slots);
}
