#pragma once

#include "GearUI/Text.h"
#include "KitUI/HUD/HudDocument.h"
#include "KitUI/HUD/HudBindings.h"
#include <optional>

namespace toy { class Application; }

namespace toy::kit { class IScene; }

namespace toy::kit::gear {

// ドラッグ開始時の矩形を基準に計算する。辺の指定がない場合は移動。
struct HudDrag
{
    UIRect initial, parent;
    Vector2 mouse;
    int horizontal{}; // -1 左、1 右
    int vertical{};   // -1 上、1 下

    UIRect Bounds(Vector2 cursor) const;
    void Apply(UILayout& layout, Vector2 cursor) const;
};

// HUD のスロットを選択し、画面内の配置や表示設定を編集する。
class HudEditor
{
public:
    HudEditor(DefinitionPaths paths, const std::string& sceneID);
    void DrawPanel(const UIRect& screen);
    // parentID が空の場合は画面直下に戻す。子孫を含めて画面上の位置を保つ。
    bool Reparent(std::string id, std::string parentID, const UIRect& screen);
    bool DeleteSelected();
    void DrawOverlay(Application& app);
    void DrawCanvas(const UIRect& root, Vector2 toolMouse, bool focused);
    void Preview(HudBindings& bindings, const UIRect& root);
    void EndPreview(IScene& owner, const UIRect& root) const;
    void CancelDrag() { drag.reset(); }
    bool Dirty() const { return ready && hud != document.Baseline(); }
    void Revert();

    void Reload();
    void Assign(const std::string& hudID);
    std::vector<std::string> AvailableHuds() const;
    std::vector<std::string> PlayerResources() const;
    void Save();
    bool AddStandardSlot(const std::string& id);
    HudLayoutDesc hud;
    std::string editMenu;
    std::vector<std::string> captureIds, capturePresets;

private:
    std::string scene, candidate;
    HudDocument document;
    std::string selected, status, newId, deleteTarget;
    bool ready{}, failed{};
    bool previewPending{};
    bool showNames{true};
    bool showSample{true};
    int samplePages{-1};
    std::string sampleText{Tr("Guide: There is a fork in the road ahead.\nTake the right path to reach the village.")};
    int newType{1};
    std::optional<HudDrag> drag;

    void DrawContents(const UIRect& screen, bool shared);
    void Changed();
    void AddSlot();
    void RefreshTextures();
    void ImageInspector(HudSlotDesc& slot);
    void MenuReference(std::string& id, bool optional);
    void MenuInspector(HudSlotDesc& slot);
    void WidgetInspector(HudSlotDesc& slot);
    void NameBoardInspector();
    void LockOnInspector();
    std::string mMarkerCharacter;
    void FontInspector(std::string& path, int& size);
    std::string mBoardStyle, mBoardId, mBoardCharacter;
    std::vector<std::string> mBoardScenes, mBoardCharacters;
    std::vector<std::string> resources;
    std::vector<std::string> fonts;
    std::vector<std::string> textures;
    std::string measuredTexture;
    int sourceWidth{}, sourceHeight{};
    bool showGuides{true};
};
} // namespace toy::kit::gear
