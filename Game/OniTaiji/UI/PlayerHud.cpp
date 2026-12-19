#include "PlayerHud.h"
#include "KitUI/HUD/HudWidgets.h"

namespace onitaiji {

void BindPlayerHud(toy::kit::HudBindings& hud, ReadPlayerHud read)
{
    using toy::kit::HudGauge;
    for (auto id : {"PlayerHP", "PlayerMP", "MagicCooldown"})
        hud.ShowGaugeWhen(id, [read] { return read().has_value(); });

    hud.BindGauge("PlayerHP", [read](HudGauge& gauge, const Vector3& normal) {
        const auto values = read();
        if (!values) return;
        const int hp = values->hp, maxHp = values->maxHp;
        gauge.SetValue(hp, maxHp);
        gauge.SetColor(hp * 10 <= maxHp * 3 ? Vector3(.95f, .25f, .2f) : normal);
    });
    hud.BindGauge("PlayerMP", [read](HudGauge& gauge, const Vector3&) {
        const auto values = read();
        if (!values) return;
        gauge.SetValue(static_cast<int>(values->mp), static_cast<int>(values->maxMp));
    });
    hud.BindGauge("MagicCooldown", [read](HudGauge& gauge, const Vector3& normal) {
        const auto values = read();
        if (!values) return;
        gauge.SetRatio(values->magicProgress);
        const bool ready = gauge.Ratio() >= 1.f;
        gauge.SetColor(ready ? normal : Vector3(.55f, .45f, .25f));
        gauge.SetText(ready ? "OK" : "...");
    });
}

} // namespace onitaiji
