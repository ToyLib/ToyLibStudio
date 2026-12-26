#pragma once
#include "KitCore/DefinitionPaths.h"

#include "UI/UILayout.h"
#include "Input/InputSystem.h"
#include "KitUI/StandardUI.h"
#include "Engine/Core/Actor.h"
#include <optional>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace toy { class MessageBoxActor; class SpriteComponent; class TextSpriteComponent; }

namespace toy::kit {

enum class HudSlotType { Panel, Gauge, Text, MessageBox, Image };

const char* HudSlotTypeName(HudSlotType type);

struct HudMessageStyle
{
    bool operator==(const HudMessageStyle&) const = default;
    bool showBackground = true;
    bool showBorder = true;
    Vector2 start{16,16}, end{16,16}; // 左上、右下の余白
    Vector2 textOffset = Vector2::Zero;
    void ApplyTo(MessageBoxActor& box, const UIRect& rect) const;
};

struct HudNineSlice
{
    bool enabled = false;
    int left = 24, top = 24, right = 24, bottom = 24;
    float cornerScale = 1.f;

    bool operator==(const HudNineSlice&) const = default;
    bool Fits(int width, int height) const
    {
        return left + right < width && top + bottom < height;
    }
};

class HudGauge;

struct HudMenuItem
{
    bool operator==(const HudMenuItem&) const = default;
    std::string label, event, question;
};

struct HudMenu
{
    bool operator==(const HudMenu&) const = default;
    std::vector<Button> buttons;
    std::vector<HudMenuItem> items;
};

struct HudGaugeSource
{
    enum class Kind { PlayerHP, PlayerResource, PlayerCooldown };
    Kind kind = Kind::PlayerHP;
    std::string resource;
    bool operator==(const HudGaugeSource&) const = default;
};

struct HudGaugeStyle
{
    bool operator==(const HudGaugeStyle&) const = default;
    float threshold = .3f;
    Vector3 alternateColor{1, 0, 0};
    // 進捗表示では満タンになるまで代替色を使い、数値の代わりに文言を出す。
    bool progress = false;
    std::string waiting, ready;
};

// widget がある場合だけ実体を自動生成する。text 省略時はゲームが表示内容を更新する。
struct HudWidgetStyle
{
    bool operator==(const HudWidgetStyle&) const = default;
    std::string font = StandardUI::FontPath;
    int fontSize = StandardUI::MenuFontSize;
    Vector3 color{1, 1, 1};
    float alpha = 1.f;
    std::optional<std::string> text;
    std::optional<std::string> clockFormat;
    std::optional<HudGaugeStyle> gauge;
    std::optional<HudGaugeSource> source;
};

struct HudSlotDesc
{
    bool operator==(const HudSlotDesc&) const = default;
    std::string id;
    HudSlotType type = HudSlotType::Panel;
    UILayout layout;
    std::string label;
    std::vector<HudSlotDesc> children;
    std::string capturePreset; // HUD 専用。シーン登録済みの定義から生成。
    std::string captureId; // Scene Layout の配置名。texture と排他。
    std::string texture; // Image のみ。Assets 相対。空の枠には何も描かない。
    int drawOrder = 100;
    HudMessageStyle message;
    HudNineSlice nineSlice;
    std::optional<HudWidgetStyle> widget;
    std::optional<HudMenu> menu;

    bool CanParent() const
    {
        return (type == HudSlotType::Panel && !menu) || type == HudSlotType::Image || type == HudSlotType::MessageBox;
    }
};

struct HudLayoutDesc
{
    bool operator==(const HudLayoutDesc&) const = default;
    std::string id;
    std::vector<HudSlotDesc> slots;
    std::vector<HudMenuItem> pauseItems;

    // 親から順に配置し、HUD 内で一意の ID から矩形を引けるようにする。
    std::map<std::string, UIRect> Resolve(const UIRect& root) const;
};

// 定義データ/Scenes/<scene>/HUD.json がなければシーンと同名の HUD を使う。
struct HudAssignment
{
    std::filesystem::path path;
    std::string hudID;
    std::string source;
};
HudAssignment LoadHudAssignment(const DefinitionPaths& paths, const std::string& sceneID);
void SaveHudAssignment(const DefinitionPaths& paths, const std::string& sceneID,
                       const HudAssignment& original, const std::string& hudID);
HudLayoutDesc LoadSceneHud(const DefinitionPaths& paths, const std::string& sceneID);

void ValidateHudLayout(const HudLayoutDesc& hud);
HudLayoutDesc ParseHudLayout(const std::string& json);
HudLayoutDesc LoadHudLayout(const std::filesystem::path& file);
std::string HudLayoutJson(const HudLayoutDesc& hud);
void SaveHudLayout(const std::filesystem::path& file, const HudLayoutDesc& hud, const std::string& original);

struct HudImage
{
    std::string texture;
    int drawOrder;
    UIRect rect;
    std::string id;
    bool visible = true;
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
    void BindGauge(std::string id, GaugeUpdate update);
    void BindGauge(std::string id, std::function<float()> ratio);
    void UpdateValues();
    void ShowGaugeWhen(std::string id, Visible condition)
    { gaugeConditions.insert_or_assign(std::move(id), std::move(condition)); }
    void ShowTextWhen(std::string id, std::function<bool(TextSpriteComponent&)> condition)
    { textConditions.insert_or_assign(std::move(id), std::move(condition)); }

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
        bool changed = false;
        int pages = -1;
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
        bool local = true;
        bool effective = true;
    };
    struct Widget
    {
        ActorHandle owner;
        HudSlotType type;
        TextSpriteComponent* text = nullptr;
        SpriteComponent* panel = nullptr;
        HudGauge* gauge = nullptr;
        bool fixedText = false;
        std::optional<std::string> clockFormat;
        std::optional<HudGaugeStyle> gaugeStyle;
        std::optional<HudGaugeSource> source;
        bool available = true;
        Vector3 color{1, 1, 1};
    };
    GaugeReader readGauge;
    std::map<std::string, Widget> widgets;
    std::function<Actor*()> createWidget;
    friend struct SceneDiagnostics;
    struct ValueBinding
    {
        HudSlotType type;
        std::function<void(const Widget&)> update;
    };
    std::map<std::string, ValueBinding> values;
    std::map<std::string, Visible> gaugeConditions;
    std::map<std::string, std::function<bool(TextSpriteComponent&)>> textConditions;
    const Widget* FindWidget(const std::string& id) const;
    void SyncWidgets();
    std::map<std::string, Binding> bindings;
    std::vector<HudImage> images;
    bool imagesChanged = false;
    bool visibilityDirty = true;
    bool imagePreview = false;
    HudLayoutDesc current;
    UIRect lastRoot;
    void Refresh(const UIRect& root);
};

} // namespace toy::kit
