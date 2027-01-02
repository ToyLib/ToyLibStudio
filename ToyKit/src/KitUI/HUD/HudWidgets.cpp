#include "KitUI/HUD/HudWidgets.h"
#include "HudWidgetBinding.h"
#include "Asset/AssetManager.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include <algorithm>
#include "Environment/TimeOfDaySystem.h"

namespace toy::kit {

// HUD の再配置や表示判定が、破棄済みの Actor に触れないようにする。
void detail::BindWidget(Actor& owner, HudBindings& hud, std::string id, HudSlotType type,
                UIRect fallback, HudBindings::Apply apply, HudBindings::Visible visible,
                HudBindings::Show show)
{
    auto handle = owner.GetHandle();
    hud.Bind(
        std::move(id), type, fallback,
        [handle, apply = std::move(apply)](const UIRect &rect, const std::string &label) {
            if (handle.Resolve())
            {
                apply(rect, label);
            }
        },
        [handle, visible = std::move(visible)] {
            return handle.Resolve() && (!visible || visible());
        },
        [handle, show = std::move(show)](bool enabled) {
            if (handle.Resolve())
            {
                show(enabled);
            }
        });
}

namespace {
SpriteComponent* Rect(Actor& owner, int order, const Vector3& color, float alpha)
{
    auto* sprite = owner.CreateComponent<SpriteComponent>(order, VisualLayer::UI);
    sprite->SetTexture(owner.GetApp()->GetAssetManager()->GetWhite1x1Texture());
    sprite->SetColor(color);
    sprite->SetAlpha(alpha);
    return sprite;
}
} // namespace

SpriteComponent* CreateHudPanel(Actor& owner, HudBindings& hud, std::string id, UIRect fallback,
    const Vector3& color, float alpha, int order, HudBindings::Visible visible)
{
    auto* panel = Rect(owner, order, color, alpha);
    detail::BindWidget(owner, hud, std::move(id), HudSlotType::Panel, fallback,
        [panel](const UIRect& r, const std::string&) {
            panel->SetOffset(Vector3(r.Left(), r.Top(), 0));
            panel->SetScale(r.size.x, r.size.y);
        }, std::move(visible), [panel](bool show) { panel->SetVisible(show); });
    return panel;
}

TextSpriteComponent* CreateHudText(Actor& owner, HudBindings& hud, std::string id, UIRect fallback,
    std::shared_ptr<TextFont> font, HudBindings::Visible visible, int order)
{
    auto* text = owner.CreateComponent<TextSpriteComponent>(order);
    text->SetFont(std::move(font));
    detail::BindWidget(owner, hud, std::move(id), HudSlotType::Text, fallback,
        [text, fallback](const UIRect& rect, const std::string&) {
            text->SetOffset(Vector3(rect.Left(), rect.Top(), 0));
            const auto size = fallback.size;
            const float scale = size.x > 0 && size.y > 0
                ? std::min(rect.size.x / size.x, rect.size.y / size.y) : 1.f;
            text->SetScale(scale, scale);
        }, std::move(visible), [text](bool show) { text->SetVisible(show); });
    return text;
}

HudGauge::HudGauge(Actor* owner, HudBindings& hud, std::string id, const HudGaugeDesc& desc,
                   HudBindings::Visible visible)
    : Component(owner), mState(std::make_unique<detail::GaugeState>())
{
    mLabel = owner->CreateComponent<TextSpriteComponent>(desc.order + 2);
    mLabel->SetFont(desc.font);
    mLabel->SetSoftShadow();
    mTrack = Rect(*owner, desc.order, desc.trackColor, desc.trackAlpha);
    mFill = Rect(*owner, desc.order + 1, desc.color, 1.f);
    mFill->SetVisible(false);
    mValue = owner->CreateComponent<TextSpriteComponent>(desc.order + 2);
    mValue->SetFont(desc.font);
    mValue->SetSoftShadow();
    detail::BindWidget(*owner, hud, std::move(id), HudSlotType::Gauge, desc.fallback,
        [this, label = desc.label](const UIRect& rect, const std::string& caption) {
            mLabel->SetText(caption.empty() ? label : caption);
            Place(rect);
        }, std::move(visible), [this](bool show) { Show(show); });
}

void HudGauge::Place(const UIRect& rect)
{
    const float scale = mState->Resize(rect);
    const float left = rect.Left() + 40 * scale;
    const float top = rect.Top() + (rect.size.y - 26 * scale) * .5f;
    mLabel->SetOffset(Vector3(rect.Left(), top, 0));
    mValue->SetOffset(Vector3(left + mState->width + 10 * scale, top, 0));
    mLabel->SetScale(scale, scale);
    mValue->SetScale(scale, scale);
    const Vector3 bar(left, rect.Top() + (rect.size.y - mState->height) * .5f, 0);
    mTrack->SetOffset(bar);
    mTrack->SetScale(mState->width, mState->height);
    mFill->SetOffset(bar);
    UpdateFill();
}

void HudGauge::Show(bool visible)
{
    mState->visible = visible;
    mLabel->SetVisible(visible);
    mValue->SetVisible(visible);
    mTrack->SetVisible(visible);
    UpdateFill();
}

HudGauge::~HudGauge() = default;
bool HudGauge::IsVisible() const { return mState->visible; }
float HudGauge::Ratio() const { return mState->ratio; }

void HudGauge::UpdateFill()
{
    mFill->SetScale(mState->FillWidth(), mState->height);
    mFill->SetVisible(mState->IsFillVisible());
}

void HudGauge::SetRatio(float ratio)
{
    mState->SetRatio(ratio);
    UpdateFill();
}

void HudGauge::SetColor(const Vector3& color) { mFill->SetColor(color); }

void HudGauge::SetText(const std::string& text)
{
    mShown.reset();
    mValue->SetText(text);
}

void HudGauge::SetValue(int value, int maximum)
{
    mState->SetValue(value, maximum);
    UpdateFill();
    if (mShown == std::pair{value, maximum})
    {
        return;
    }
    mShown.emplace(value, maximum);
    mValue->SetText(std::to_string(value) + "/" + std::to_string(maximum));
}

void HudGauge::SetFont(const std::shared_ptr<TextFont>& font)
{
    if (mLabel->GetFont() == font)
    {
        return;
    }
    mLabel->SetFont(font);
    mValue->SetFont(font);
}

const HudBindings::Widget* HudBindings::FindWidget(const std::string& id) const
{
    auto it = widgets.find(id);
    return it != widgets.end() && it->second.owner.Resolve() ? &it->second : nullptr;
}

TextSpriteComponent* HudBindings::Text(const std::string& id) const
{
    auto* w = FindWidget(id);
    return w ? w->text : nullptr;
}

SpriteComponent* HudBindings::Panel(const std::string& id) const
{
    auto* w = FindWidget(id);
    return w ? w->panel : nullptr;
}

HudGauge* HudBindings::Gauge(const std::string& id) const
{
    auto* w = FindWidget(id);
    return w ? w->gauge : nullptr;
}

void HudBindings::BindText(std::string id, TextUpdate update)
{
    CheckBindingId(id);
    values.insert_or_assign(std::move(id), ValueBinding{HudSlotType::Text,
        [update = std::move(update)](const Widget& w) { update(*w.text, w.color); }});
}

void HudBindings::BindText(std::string id, std::function<std::string()> text)
{
    BindText(std::move(id), [text = std::move(text)](TextSpriteComponent& label, const Vector3&) {
        label.SetText(text());
    });
}

HudBindings::GaugeId HudBindings::BindGauge(std::string id, GaugeUpdate update, Visible visible)
{
    CheckBindingId(id);
    const auto registration = ++mNextGauge;
    values.insert_or_assign(std::move(id), ValueBinding{HudSlotType::Gauge,
        [update = std::move(update)](const Widget& w)
        {
            update(*w.gauge, w.color);
        }, registration, std::move(visible)});
    return registration;
}

HudBindings::GaugeId HudBindings::BindGauge(std::string id, std::function<float()> ratio)
{
    return BindGauge(std::move(id), [ratio = std::move(ratio)](HudGauge& gauge, const Vector3&)
    {
        gauge.SetRatio(ratio());
    });
}

bool HudBindings::UnbindGauge(const std::string& id, GaugeId registration)
{
    const auto it = values.find(id);
    if (!registration || it == values.end() || it->second.registration != registration)
    {
        return false;
    }
    // 空の登録は値を供給しない。次の BindGauge で非表示も含めて置換する。
    it->second = ValueBinding{HudSlotType::Gauge, {}};
    return true;
}

void HudBindings::UpdateValues()
{
    for (auto& [id, w] : widgets)
    {
        auto* owner = w.owner.Resolve();
        if (!owner)
        {
            continue;
        }
        // 既存のシーンが明示的に登録した値を優先し、未登録の部品は HUD 定義から読む。
        if (auto it = values.find(id); it != values.end() && w.type == it->second.type)
        {
            w.available = bool(it->second.update);
            if (!w.available)
            {
                continue;
            }
            it->second.update(w);
        }
        else if (w.source && w.gauge)
        {
            w.available = readGauge && readGauge(*w.source, *w.gauge);
            if (!w.available)
            {
                continue;
            }
        }
        else if (!w.clockFormat)
        {
            continue;
        }

        if (w.gauge && w.gaugeStyle)
        {
            const auto& style = *w.gaugeStyle;
            const float ratio = w.gauge->Ratio();
            const bool alternate = style.progress ? ratio < 1.f : ratio <= style.threshold;
            w.gauge->SetColor(alternate ? style.alternateColor : w.color);
            if (style.progress)
            {
                w.gauge->SetText(alternate ? style.waiting : style.ready);
            }
        }
        if (!w.clockFormat || !w.text)
        {
            continue;
        }
        auto* clock = owner->GetApp()->GetTimeOfDaySystem();
        if (!clock)
        {
            continue;
        }
        auto text = *w.clockFormat;
        auto replace = [&](const std::string& token, int value) {
            const auto digits = (value < 10 ? "0" : "") + std::to_string(value);
            for (size_t i = 0; (i = text.find(token, i)) != std::string::npos; i += digits.size())
            {
                text.replace(i, token.size(), digits);
            }
        };
        replace("{HH}", clock->GetHour());
        replace("{mm}", clock->GetMinute());
        if (w.text->GetText() != text)
        {
            w.text->SetText(text);
        }
    }
}

// スロットの定義と既存のウィジェットを照合し、レイアウトに合わせて表示内容を同期する。
void HudBindings::SyncWidgets()
{
    std::map<std::string, const HudSlotDesc*> requested;
    auto collect = [&](auto& self, const std::vector<HudSlotDesc>& slots) -> void {
        for (const auto& slot : slots)
        {
            if (slot.widget)
            {
                requested.emplace(slot.id, &slot);
            }
            self(self, slot.children);
        }
    };
    collect(collect, current.slots);

    // 同じ ID・型ならプレビュー中も値を保持する。削除と型変更では自動生成分だけを外す。
    std::erase_if(widgets, [&](const auto& pair) {
        const auto& [id, w] = pair;
        auto it = requested.find(id);
        auto* owner = w.owner.Resolve();
        if (owner && it != requested.end() && it->second->type == w.type)
        {
            return false;
        }
        if (owner)
        {
            bindings.at(id).show(false);
            owner->DestroyActor();
        }
        bindings.erase(id);
        return true;
    });

    for (const auto& [id, slot] : requested)
    {
        // 同じ ID の手動登録があれば既存の C++ 部品を優先する。
        if (!widgets.contains(id) && bindings.contains(id))
        {
            continue;
        }
        auto& w = widgets[id];
        const auto& style = *slot->widget;
        w.color = style.color;
        w.clockFormat = style.clockFormat;
        if (w.gauge && w.gaugeStyle && w.gaugeStyle->progress && (!style.gauge || !style.gauge->progress))
        {
            w.gauge->SetText({});
        }
        if (w.gauge && w.source != style.source)
        {
            w.gauge->SetText({});
            w.gauge->SetRatio(0);
        }
        w.source = style.source;
        // ゲージは UpdateValues で値を取得できた場合だけ表示する。
        w.available = false;
        w.gaugeStyle = style.gauge;
        auto* owner = w.owner.Resolve();
        if (!owner)
        {
            owner = createWidget();
            w.owner = owner->GetHandle();
            w.type = slot->type;
        }
        if (slot->type == HudSlotType::Panel)
        {
            if (!w.panel)
            {
                w.panel = CreateHudPanel(*owner, *this, id, {}, style.color, style.alpha, 90, [this, id]
                {
                    const auto it = panelConditions.find(id);
                    return it == panelConditions.end() || !it->second || it->second();
                });
            }
            w.panel->SetColor(style.color);
            w.panel->SetAlpha(style.alpha);
            continue;
        }

        auto* assets = owner->GetApp()->GetAssetManager();
        const auto [fontMount, fontRelative] = assets->SplitPath(style.font);
        auto font = assets->GetFont(fontMount, fontRelative, style.fontSize);
        if (!font)
        {
            const auto [fallbackMount, fallbackRelative] = assets->SplitPath(HudWidgetStyle{}.font);
            font = assets->GetFont(fallbackMount, fallbackRelative, style.fontSize);
        }
        if (slot->type == HudSlotType::Text)
        {
            if (!w.text)
            {
                w.text = CreateHudText(*owner, *this, id, {}, font, [this, id] {
                    auto it = textConditions.find(id);
                    return it == textConditions.end() || it->second(*Text(id));
                });
            }
            w.text->SetShadow(style.shadow.offset, style.shadow.enabled ? style.shadow.opacity : 0.0f);
            if (w.text->GetFont() != font)
            {
                w.text->SetFont(font);
            }
            if (w.text->GetColor() != style.color)
            {
                w.text->SetColor(style.color);
            }
            if (style.text)
            {
                w.text->SetText(*style.text);
            }
            else if (w.fixedText)
            {
                w.text->SetText({});
            }
            w.fixedText = style.text.has_value() || style.clockFormat.has_value();
        }
        else if (slot->type == HudSlotType::Gauge)
        {
            if (!w.gauge)
            {
                w.gauge = owner->CreateComponent<HudGauge>(*this, id, HudGaugeDesc{.font = font, .color = style.color},
                    [this, id] {
                        if (!widgets.at(id).available)
                        {
                            return false;
                        }
                        if (auto value = values.find(id); value != values.end() && value->second.type == HudSlotType::Gauge)
                        {
                            const auto& binding = value->second;
                            if (!binding.update || (binding.visible && !binding.visible()))
                            {
                                return false;
                            }
                        }
                        const auto it = gaugeConditions.find(id);
                        return it == gaugeConditions.end() || !it->second || it->second();
                    });
            }
            w.gauge->SetFont(font);
            w.gauge->SetColor(style.color);
        }
    }
}

} // namespace toy::kit
