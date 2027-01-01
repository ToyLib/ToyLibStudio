#include "HudEditor.h"
#include <stdexcept>
#include "GearUI/Text.h"

using toy::kit::gear::Tr;

namespace toy::kit::gear {

HudEditor::HudEditor(DefinitionPaths paths, const std::string& sceneID)
    : document(std::move(paths), sceneID)
{
    if (!DefinitionPaths::ValidId(sceneID))
    {
        status = Tr("A valid scene ID is required.");
        failed = true;
        return;
    }
    scene = sceneID;
    Reload();
}

// 共有 HUD では別シーンのプレイヤーが使うリソースも選択可能にする。
std::vector<std::string> HudEditor::PlayerResources() const
{
    return document.PlayerResources();
}

std::vector<std::string> HudEditor::AvailableHuds() const
{
    return document.AvailableHuds();
}

void HudEditor::Assign(const std::string& hudID)
{
    if (Dirty())
    {
        throw std::runtime_error(Tr("Save or reload HUD before assigning."));
    }
    document.Assign(hudID);
    Reload();
}

void HudEditor::Revert()
{
    if (!ready)
    {
        return;
    }
    hud = document.Baseline();
    selected.clear();
    CancelDrag();
    Changed();
}

void HudEditor::Reload()
{
    try
    {
        RefreshTextures();
        document.Reload();
        mBoardScenes = document.AssignedScenes();
        mBoardCharacters = document.CharacterIds();
        mBoardStyle.clear();
        mBoardId.clear();
        mBoardCharacter.clear();
        mMarkerCharacter.clear();
        candidate = document.Id();
        hud = document.Baseline();
        selected.clear();
        drag.reset();
        failed = false;
        ready = previewPending = true;
        status = document.IsNew() ? Tr("Add a slot to create this HUD.") : "";
    }
    catch (const std::exception& e)
    {
        if (!ready)
        {
            candidate = document.Id();
        }
        failed = true;
        status = Tr(e.what());
    }
}

void HudEditor::Save()
{
    document.Save(hud);
    failed = false;
    status = Tr("HUD saved.");
}

} // namespace toy::kit::gear
