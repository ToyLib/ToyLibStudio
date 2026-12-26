#pragma once
#include "KitObject/EffectActorDesc.h"

namespace toy::kit {
EffectActorDesc ParseEffectActor(const std::string& json);
std::string EffectActorJson(const EffectActorDesc& desc);
}
