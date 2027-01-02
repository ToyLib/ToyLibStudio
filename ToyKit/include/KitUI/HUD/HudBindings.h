#pragma once
#include "KitUI/HUD/HudLayoutDesc.h"
#include "Engine/Core/Actor.h"
#include <functional>

namespace toy { class MessageBoxActor; class SpriteComponent; class TextSpriteComponent; }

namespace toy::kit {

class HudGauge;

void ApplyHudMessageStyle(MessageBoxActor& box, const UIRect& rect, const HudMessageStyle& style);

struct HudImage
{
    std::string texture;
    int drawOrder;
    UIRect rect;
    std::string id;
    bool visible{true};
    HudNineSlice nineSlice;
    std::string captureId;
    std::string capturePreset;
};

// シーンの初期化中に登録し、対象の UI はシーン終了まで保持する。
// ID がない場合や型が異なる場合も既定位置に戻し、直前のプレビューを残さない。
class HudBindings
{
public:
    using Apply = std::function<void(const UIRect&, const std::string&)>;
    using Visible = std::function<bool()>;
    using Show = std::function<void(bool)>;
    // SetLayout 後に取得する。削除・型変更後は再取得が必要。未定義または型違いは nullptr。
    TextSpriteComponent* Text(const std::string& id) const;
    SpriteComponent* Panel(const std::string& id) const;
    HudGauge* Gauge(const std::string& id) const;
    void SetWidgetFactory(std::function<Actor*()> create) { createWidget = std::move(create); }
    // DefineUI で登録。初回、再読込、各 Tick の最後に現在の部品へ適用する。
    // 第2引数の色は Layout の設定値。部品の参照はコールバック内だけで使用する。
    using TextUpdate = std::function<void(TextSpriteComponent&, const Vector3&)>;
    // false はプレイヤー不在などで現在値が得られない状態。該当ゲージだけを隠す。
    using GaugeReader = std::function<bool(const HudGaugeSource&, HudGauge&)>;
    void SetGaugeReader(GaugeReader reader) { readGauge = std::move(reader); }
    using GaugeUpdate = std::function<void(HudGauge&, const Vector3&)>;
    // id は HUD のスロット ID。BindText と BindGauge は同じ ID への最後の登録を使う。
    // 対応する部品が未生成、または型が違う間はコールバックを呼ばない。
    // 再読込でも評価されるため、加点やタイマー更新はシーンの Update で済ませておく。
    void BindText(std::string id, TextUpdate update);
    void BindText(std::string id, std::function<std::string()> text);
    // 登録に付随する条件と ShowGaugeWhen のスロット条件は両方を評価する。
    using GaugeId = uint64_t;
    GaugeId BindGauge(std::string id, GaugeUpdate update, Visible visible = {});
    GaugeId BindGauge(std::string id, std::function<float()> ratio);
    // 登録が同じ場合だけ解除し、再登録まで専用スロットを隠す。
    bool UnbindGauge(const std::string& id, GaugeId registration);
    void UpdateValues();
    // 自動生成パネルの表示条件は子スロットにも適用される。
    void ShowPanelWhen(std::string id, Visible condition)
    {
        CheckBindingId(id);
        panelConditions.insert_or_assign(std::move(id), std::move(condition));
    }
    void ShowGaugeWhen(std::string id, Visible condition)
    { CheckBindingId(id); gaugeConditions.insert_or_assign(std::move(id), std::move(condition)); }
    void ShowTextWhen(std::string id, std::function<bool(TextSpriteComponent&)> condition)
    { CheckBindingId(id); textConditions.insert_or_assign(std::move(id), std::move(condition)); }

    void Bind(std::string id, HudSlotType type, UIRect fallback, Apply apply,
              Visible visible = {}, Show show = {});
    // 登録時の矩形を、HUD に対応するスロットがない場合の配置に使う。
    void BindMessageBox(std::string id, MessageBoxActor* box);
    using ApplyMessageBox = std::function<void(const UIRect&, const HudMessageStyle&)>;
    void BindMessageBox(std::string id, UIRect fallback, ApplyMessageBox apply, Visible visible);
    void UpdateVisibility();
    void SetImagePreview(bool enabled);
    void SetMessagePreview(const std::string& id, const std::string& text);
    struct MessagePreview
    {
        std::string id, text;
        UIRect rect;
        HudMessageStyle style;
        bool changed{};
        int pages{-1};
    };
    MessagePreview preview;
    bool Empty() const { return bindings.empty() && images.empty(); }
    const std::vector<HudImage>& Images() const { return images; }
    bool ImagesChanged() const { return imagesChanged; }
    void MarkImagesApplied() { imagesChanged = false; }
    // 自動生成した部品は下書きの型と比較しない。
    std::optional<HudSlotType> ManualType(const std::string& id) const
    {
        const auto it = bindings.find(id);
        if (it == bindings.end() || widgets.contains(id))
        {
            return {};
        }
        return it->second.type;
    }
    const HudLayoutDesc& Layout() const { return current; }
    void SetLayout(HudLayoutDesc layout, const UIRect& root);
    void Resize(const UIRect& root);

private:
    struct Binding
    {
        HudSlotType type;
        UIRect fallback;
        std::function<void(const UIRect&, const HudSlotDesc*)> apply;
        Visible visible;
        Show show;
        bool local{true};
        bool effective{true};
    };
    struct Widget
    {
        ActorHandle owner;
        HudSlotType type;
        TextSpriteComponent* text{};
        SpriteComponent* panel{};
        HudGauge* gauge{};
        bool fixedText{};
        std::optional<std::string> clockFormat;
        std::optional<HudGaugeStyle> gaugeStyle;
        std::optional<HudGaugeSource> source;
        bool available{};
        Vector3 color{1, 1, 1};
    };
    GaugeReader readGauge;
    std::map<std::string, Widget> widgets;
    std::function<Actor*()> createWidget;
    friend struct SceneDiagnostics;
    friend class IScene;
    void CheckBindingId(const std::string& id) const;
    bool installingLayout{};
    std::function<void(const HudLayoutDesc&)> syncActorHud;
    std::function<void(const HudLayoutDesc&)> syncStandardHud;
    struct ValueBinding
    {
        HudSlotType type;
        std::function<void(const Widget&)> update;
        GaugeId registration{};
        Visible visible;
    };
    GaugeId mNextGauge{};
    std::map<std::string, ValueBinding> values;
    std::map<std::string, Visible> panelConditions;
    std::map<std::string, Visible> gaugeConditions;
    std::map<std::string, std::function<bool(TextSpriteComponent&)>> textConditions;
    const Widget* FindWidget(const std::string& id) const;
    void SyncWidgets();
    std::map<std::string, Binding> bindings;
    std::vector<HudImage> images;
    bool imagesChanged{};
    bool visibilityDirty{true};
    bool imagePreview{};
    HudLayoutDesc current;
    UIRect lastRoot;
    void Refresh(const UIRect& root);
};

} // namespace toy::kit
