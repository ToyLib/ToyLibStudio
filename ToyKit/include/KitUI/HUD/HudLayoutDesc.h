#pragma once
#include "UI/UILayout.h"
#include "Graphics/Billboard/NameBoardDistance.h"
#include "Input/InputSystem.h"
#include "KitUI/StandardUI.h"
#include <map>
#include <set>
#include <optional>
#include <string>
#include <vector>

namespace toy::kit {

enum class HudSlotType { Panel, Gauge, Text, MessageBox, Image };

const char* HudSlotTypeName(HudSlotType type);

struct HudMessageStyle
{
    bool operator==(const HudMessageStyle&) const = default;
    bool showBackground{true};
    bool showBorder{true};
    Vector2 start{16,16}, end{16,16}; // 左上、右下の余白
    Vector2 textOffset{};
};

struct HudNineSlice
{
    bool enabled{};
    int left{24}, top{24}, right{24}, bottom{24};
    float cornerScale{1.f};

    bool operator==(const HudNineSlice&) const = default;
    bool Fits(int width, int height) const
    {
        return left + right < width && top + bottom < height;
    }
};

struct HudMenu
{
    bool operator==(const HudMenu&) const = default;
    std::vector<Button> buttons;
    std::string id;
};

struct HudGaugeSource
{
    enum class Kind { PlayerHP, PlayerResource, PlayerCooldown };
    Kind kind{Kind::PlayerHP};
    std::string resource;
    bool operator==(const HudGaugeSource&) const = default;
};

struct HudGaugeStyle
{
    bool operator==(const HudGaugeStyle&) const = default;
    float threshold{.3f};
    Vector3 alternateColor{1, 0, 0};
    // 進捗表示では満タンになるまで代替色を使い、数値の代わりに文言を出す。
    bool progress{};
    std::string waiting, ready;
};

struct HudTextShadow
{
    static constexpr float kMaxOffset{16384.0f};
    static constexpr float kMinOffset{-kMaxOffset};

    bool operator==(const HudTextShadow&) const = default;
    bool enabled{};
    float opacity{0.8f};
    Vector2 offset{2.0f, 2.0f};
};

// widget がある場合だけ実体を自動生成する。text 省略時はゲームが表示内容を更新する。
struct HudWidgetStyle
{
    bool operator==(const HudWidgetStyle&) const = default;
    std::string font{StandardUI::FontPath};
    int fontSize{StandardUI::MenuFontSize};
    Vector3 color{1, 1, 1};
    float alpha{1.f};
    std::optional<std::string> text;
    std::optional<std::string> clockFormat;
    std::optional<HudGaugeStyle> gauge;
    std::optional<HudGaugeSource> source;
    HudTextShadow shadow{};
};

struct HudSlotDesc
{
    bool operator==(const HudSlotDesc&) const = default;
    std::string id;
    HudSlotType type{HudSlotType::Panel};
    UILayout layout;
    std::string label;
    std::vector<HudSlotDesc> children;
    std::string capturePreset; // HUD 専用。シーン登録済みの定義から生成。
    std::string captureId; // Scene Layout の配置名。texture と排他。
    std::string texture; // Image のみ。Assets 相対。空の枠には何も描かない。
    int drawOrder{100};
    HudMessageStyle message;
    HudNineSlice nineSlice;
    std::optional<HudWidgetStyle> widget;
    std::optional<HudMenu> menu;

    bool CanParent() const
    {
        return (type == HudSlotType::Panel && !menu) || type == HudSlotType::Image || type == HudSlotType::MessageBox;
    }
};

namespace StandardHud {
inline constexpr char InteractionHint[] = "InteractionHint";
inline constexpr char DialogueBox[] = "DialogueBox";
// 追加時はテンプレートをコピーする。ID と型は固定。
const std::vector<HudSlotDesc>& Slots();
const HudSlotDesc* Find(const std::string& id);
}

struct NameBoardStyle
{
    bool operator==(const NameBoardStyle&) const = default;
    std::string font{StandardUI::FontPath};
    int fontSize{26};
    Vector3 color{1, 1, 1};
    bool outline{true};
    bool showHp{};
};

struct HudNameBoards
{
    bool operator==(const HudNameBoards&) const = default;
    bool enabled{true};
    std::map<std::string, NameBoardStyle> styles;
    std::string defaultStyle;
    // 空のスタイル ID は明示的な非表示。
    std::map<std::string, std::string> characters;
    NameBoardDistance distance;
    std::map<std::string, NameBoardDistance> scenes;

    const NameBoardStyle* Find(const std::string& character) const;
    NameBoardDistance Distance(const std::string& scene) const;
    void Rename(const std::string& id, const std::string& next);
    bool Remove(const std::string& id);
    void Validate() const;
};

struct HudLockOnMarkers
{
    bool operator==(const HudLockOnMarkers&) const = default;
    bool enabled{true};
    std::string candidate;
    std::string locked;
    Vector2 size{5.f, 5.f};
    float groundLift{.2f};
    bool fitToGroundPlane{true};
    // 未指定なら全候補、空集合なら対象なし。
    std::optional<std::set<std::string>> characters;

    bool Includes(const std::string& id) const { return !characters || characters->contains(id); }

    void Validate() const;
};

struct HudLayoutDesc
{
    bool operator==(const HudLayoutDesc&) const = default;
    std::string id;
    std::vector<HudSlotDesc> slots;
    std::string pauseMenu;
    HudNameBoards nameBoards;
    HudLockOnMarkers lockOnMarkers;

    const HudSlotDesc* Find(const std::string& id) const;
    void Validate() const;
    // ProjectDefaults では HUD 自体の ID を省略できる。
    void ValidateSlots() const;

    // 親から順に配置し、HUD 内で一意の ID から矩形を引けるようにする。
    std::map<std::string, UIRect> Resolve(const UIRect& root) const;
};

} // namespace toy::kit
