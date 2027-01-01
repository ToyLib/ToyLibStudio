#pragma once
#include "KitWorld/Effect/EffectActorDesc.h"

namespace toy::kit {
EffectActorDesc ParseEffectActor(const std::string& json);
std::string EffectActorJson(const EffectActorDesc& desc);
}
