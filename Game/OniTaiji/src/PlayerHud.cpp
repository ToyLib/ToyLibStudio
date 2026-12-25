#include "PlayerHud.h"
#include "KitUI/HUD/HudWidgets.h"

namespace onitaiji {

// シーンが供給する現在値から HP、MP、魔法の再使用までのゲージを更新する。
void BindPlayerHud(toy::kit::HudBindings& hud,
                   std::function<std::optional<PlayerHudValues>()> read)
{
    // 表示判定と値の更新は別々に呼ばれるため、各コールバックで現在のプレイヤーを確認する。
    hud.ShowGaugeWhen("PlayerHP", [read] {
        const auto values = read();
        return values && values->status.has_value();
    });
    for (auto id : {"PlayerMP", "MagicCooldown"})
    {
        hud.ShowGaugeWhen(id, [read] { return read().has_value(); });
    }

    hud.BindGauge("PlayerHP", [read](toy::kit::HudGauge& gauge, const Vector3&) {
        const auto values = read();
        if (!values || !values->status)
        {
            return;
        }
        const int hp = values->status->hp, maxHp = values->status->maxHp;
        gauge.SetValue(hp, maxHp);
    });
    hud.BindGauge("PlayerMP", [read](toy::kit::HudGauge& gauge, const Vector3&) {
        const auto values = read();
        if (!values)
        {
            return;
        }
        // MP は毎フレーム小数で回復する。整数にするのは表示するときだけ。
        gauge.SetValue(static_cast<int>(values->mp), static_cast<int>(values->maxMp));
    });
    hud.BindGauge("MagicCooldown", [read](toy::kit::HudGauge& gauge, const Vector3&) {
        const auto values = read();
        if (!values)
        {
            return;
        }
        // ゲージが満ちると待ち時間が終了する。個々の魔法に必要な MP は別途判定する。
        gauge.SetRatio(values->magicProgress);
    });
}

} // namespace onitaiji
