#pragma once

#include <functional>
#include <optional>

namespace toy::kit { class HudBindings; }

namespace onitaiji {

struct PlayerHudValues
{
    int hp, maxHp;
    float mp, maxMp, magicProgress;
};

using ReadPlayerHud = std::function<std::optional<PlayerHudValues>()>;
void BindPlayerHud(toy::kit::HudBindings& hud, ReadPlayerHud read);

} // namespace onitaiji
