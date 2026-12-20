#pragma once

#include <functional>
#include <optional>

namespace toy::kit { class HudBindings; }

namespace onitaiji {

// シーンが読み取った瞬間の値。ゲージにはプレイヤー本体や魔法の所有権を渡さない。
struct PlayerHudValues
{
    int hp, maxHp;
    float mp, maxMp, magicProgress;
};

// read が空の optional を返す間は、3 本のゲージをまとめて非表示にする。
void BindPlayerHud(toy::kit::HudBindings& hud,
                   std::function<std::optional<PlayerHudValues>()> read);

} // namespace onitaiji
