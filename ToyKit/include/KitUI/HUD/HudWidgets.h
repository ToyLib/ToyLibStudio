#pragma once

#include "KitUI/HUD/HudLayoutDesc.h"
#include "Engine/Core/Component.h"
#include <memory>
#include <optional>
#include <utility>

namespace toy {
class SpriteComponent;
class TextSpriteComponent;
class TextFont;
}

namespace toy::kit {
namespace detail { struct GaugeState; }

// 部品は owner が所有する。シーン初期化中、HudBindings::SetLayout より前に生成する。
SpriteComponent* CreateHudPanel(Actor& owner, HudBindings& hud, std::string id, UIRect fallback,
    const Vector3& color, float alpha, int order = 90, HudBindings::Visible visible = {});
TextSpriteComponent* CreateHudText(Actor& owner, HudBindings& hud, std::string id, UIRect fallback,
    std::shared_ptr<TextFont> font, HudBindings::Visible visible = {}, int order = 100);

struct HudGaugeDesc
{
    UIRect fallback;
    std::shared_ptr<TextFont> font;
    std::string label;
    Vector3 color{1, 1, 1};
    Vector3 trackColor{0.2f, 0.2f, 0.22f};
    float trackAlpha = 0.9f;
    int order = 91;
};

// ラベル、バー、数値を一つの Gauge スロットに配置する。
class HudGauge final : public Component
{
public:
    HudGauge(Actor* owner, HudBindings& hud, std::string id, const HudGaugeDesc& desc,
             HudBindings::Visible visible = {});
    void SetValue(int value, int maximum);
    void SetRatio(float ratio);
    void SetFont(const std::shared_ptr<TextFont>& font);
    void SetText(const std::string& text);
    void SetColor(const Vector3& color);
    ~HudGauge() override;
    float Ratio() const;
    bool IsVisible() const;

private:
    void Place(const UIRect& rect);
    void Show(bool visible);
    TextSpriteComponent* mLabel;
    TextSpriteComponent* mValue;
    SpriteComponent* mTrack;
    SpriteComponent* mFill;
    void UpdateFill();
    std::unique_ptr<detail::GaugeState> mState;
    std::optional<std::pair<int, int>> mShown;
};

} // namespace toy::kit
