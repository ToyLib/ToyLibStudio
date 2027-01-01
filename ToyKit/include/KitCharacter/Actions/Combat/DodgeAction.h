#pragma once

#include "KitCharacter/Behavior/CharacterBehavior.h"

namespace toy::kit::runtime {

// プレビューには開始時に確定した軌道を渡す。入力や現在の向きから再計算しない。
struct DodgeProgress
{
    Vector3 origin{}, destination{};
    bool recovering{}, protectedNow{};
};

std::optional<DodgeProgress> InspectDodge(const ActionInstance& instance);

} // namespace toy::kit::runtime
