#include "HudEditor.h"
#include "KitCharacter/CharacterFile.h"
#include <set>
#include "KitStudio/GearPaths.h"
#include <algorithm>
#include <fstream>
#include <stdexcept>
#include "GearUI/Text.h"

using toy::kit::gear::Tr;

namespace toy::kit::gear {

namespace {
namespace fs = std::filesystem;
std::string Read(const fs::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    if (!stream)
    {
        throw std::runtime_error(Tr("Cannot read HUD file"));
    }
    return std::string(std::istreambuf_iterator<char>(stream), {});
}

} // namespace

HudEditor::HudEditor(const fs::path& assets, const std::string& sceneID)
    : assetRoot(assets)
{
    if (!GearPaths::ValidId(sceneID))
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
    const GearPaths paths(assetRoot);
    std::set<std::string> ids;
    for (const auto& path : paths.Files(GearPaths::Characters, {".json"}))
    {
        try
        {
            const auto player = character::ReadCharacter(paths.Resolve(path));
            if (player.role != CharacterRole::Player) continue;
            for (const auto& [id, desc] : player.resources) ids.insert(id);
        }
        catch (const std::exception&)
        {
            // 編集途中のキャラクターがあっても他の候補は表示する。
        }
    }
    return {ids.begin(), ids.end()};
}

std::vector<std::string> HudEditor::AvailableHuds() const
{
    std::vector<std::string> ids;
    std::error_code ec;
    for (fs::directory_iterator it(GearPaths(assetRoot).Resolve(GearPaths::Folder(GearPaths::HUDs)), ec), end; !ec && it != end; it.increment(ec))
    {
        const auto& path = it->path();
        const auto id = path.stem().string();
        if (path.extension() == ".json" && id != scene && GearPaths::ValidId(id) && it->is_regular_file(ec))
        {
            ids.push_back(id);
        }
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

void HudEditor::Assign(const std::string& hudID)
{
    if (Dirty())
    {
        throw std::runtime_error(Tr("Save or reload HUD before assigning."));
    }
    SaveHudAssignment(assetRoot, scene, assignment, hudID);
    Reload();
}

void HudEditor::Revert()
{
    if (!ready) return;
    hud = baseline;
    selected.clear();
    CancelDrag();
    Changed();
}

void HudEditor::Reload()
{
    try
    {
        RefreshTextures();
        // 読み込み失敗時に現在の編集内容が消えないよう、割り当てとレイアウトを揃えてから入れ替える。
        auto nextAssignment = LoadHudAssignment(assetRoot, scene);
        auto nextFile = GearPaths(assetRoot).Resolve(GearPaths::HUD(nextAssignment.hudID));
        const bool exists = fs::exists(nextFile);
        if (!ready)
        {
            assignment = nextAssignment;
            candidate = assignment.hudID;
        }
        if (!exists && nextAssignment.hudID != scene)
        {
            throw std::runtime_error(Tr("Missing shared HUD. Assign another HUD or choose Scene Default."));
        }
        auto source = exists ? Read(nextFile) : std::string{};
        HudLayoutDesc next;
        if (exists)
        {
            next = ParseHudLayout(source);
        }
        else
        {
            next.id = scene;
        }
        assignment = std::move(nextAssignment);
        candidate = assignment.hudID;
        file = std::move(nextFile);
        hud = std::move(next);
        original = std::move(source);
        selected.clear();
        drag.reset();
        baseline = hud;
        failed = false;
        ready = previewPending = true;
        status = original.empty() ? Tr("Add a slot to create this HUD.") : "";
    }
    catch (const std::exception& e)
    {
        failed = true;
        status = e.what();
    }
}

void HudEditor::Save()
{
    if (!ready)
    {
        throw std::runtime_error(Tr("No HUD loaded"));
    }
    if (LoadHudAssignment(assetRoot, scene).source != assignment.source)
    {
        throw std::runtime_error(Tr("Scene HUD changed on disk. Reload before saving."));
    }
    SaveHudLayout(file, hud, original);
    original = Read(file);
    baseline = hud;
    failed = false;
    status = Tr("HUD saved.");
}

} // namespace toy::kit::gear
