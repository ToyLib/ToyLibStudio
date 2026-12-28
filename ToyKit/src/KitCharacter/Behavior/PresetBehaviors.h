#pragma once
#include "KitCharacter/Module/CharacterRegistry.h"

namespace toy::kit::runtime {
// Lua と同じ宣言を使い、実装だけを State ごとに切り替える。
using PresetFactory = decltype(CharacterRegistry::BehaviorSpec::create);
PresetFactory NativePreset(const std::string& id);
}
