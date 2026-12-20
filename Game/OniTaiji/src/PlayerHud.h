#pragma once

#include "KitCharacter/CharacterCreateInfo.h"
#include <functional>
#include <optional>

namespace toy::kit { class HudBindings; }

namespace onitaiji {

// シーンが読み取った瞬間の値。ゲージにはプレイヤー本体や魔法の所有権を渡さない。
struct PlayerHudValues
{
    std::optional<toy::kit::CharacterStatus> status;
    float mp, maxMp, magicProgress;
};

// 個体がなければ全ゲージを隠し、HP 未設定なら HP だけを隠す。
void BindPlayerHud(toy::kit::HudBindings& hud,
                   std::function<std::optional<PlayerHudValues>()> read);

} // namespace onitaiji
