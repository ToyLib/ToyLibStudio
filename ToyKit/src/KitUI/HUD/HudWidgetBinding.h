#pragma once

#include "KitUI/HUD/HudBindings.h"
#include <algorithm>

namespace toy { class Actor; }

namespace toy::kit::detail {

void BindWidget(Actor& owner, HudBindings& hud, std::string id, HudSlotType type,
                UIRect fallback, HudBindings::Apply apply, HudBindings::Visible visible,
                HudBindings::Show show);

// 描画に依存しないゲージの表示状態。再配置しても進捗と親の表示条件を保つ。
struct GaugeState
{
    float width{}, height{}, ratio{};
    bool visible{true};

    float Resize(const UIRect& rect)
    {
        // 316×26 を基準に文字の縦横比を保ち、残りの幅をバーに割り当てる。
        const float scale = std::min(rect.size.x / 316.f, rect.size.y / 26.f);
        width = rect.size.x - 136 * scale;
        height = rect.size.y * (16.f / 26.f);
        return scale;
    }
    void SetRatio(float value) { ratio = std::clamp(value, 0.f, 1.f); }
    static float ValueRatio(int value, int maximum)
    {
        return maximum > 0 ? static_cast<float>(value) / maximum : 0.f;
    }
    void SetValue(int value, int maximum)
    {
        SetRatio(ValueRatio(value, maximum));
    }
    float FillWidth() const { return width * ratio; }
    bool IsFillVisible() const { return visible && ratio > 0; }
};

} // namespace toy::kit::detail
