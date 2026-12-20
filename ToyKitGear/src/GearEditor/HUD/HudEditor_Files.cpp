#include "HudEditor.h"
#include "KitStudio/StudioPaths.h"
#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace toy::kit::gear {

namespace {
namespace fs = std::filesystem;
std::string Read(const fs::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    if (!stream)
    {
        throw std::runtime_error("Cannot read HUD file");
    }
    return std::string(std::istreambuf_iterator<char>(stream), {});
}

} // namespace

HudEditor::HudEditor(const fs::path& assets, const std::string& sceneID)
    : assetRoot(assets)
{
    if (!StudioPaths::ValidId(sceneID))
    {
        status = "A valid scene ID is required.";
        failed = true;
        return;
    }
    scene = sceneID;
    Reload();
}

std::vector<std::string> HudEditor::AvailableHuds() const
{
    std::vector<std::string> ids;
    std::error_code ec;
    for (fs::directory_iterator it(StudioPaths(assetRoot).Resolve(StudioPaths::Folder(StudioPaths::HUDs)), ec), end; !ec && it != end; it.increment(ec))
    {
        const auto& path = it->path();
        const auto id = path.stem().string();
        if (path.extension() == ".json" && id != scene && StudioPaths::ValidId(id) && it->is_regular_file(ec))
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
        throw std::runtime_error("Save or reload HUD before assigning.");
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
        auto nextFile = StudioPaths(assetRoot).Resolve(StudioPaths::HUD(nextAssignment.hudID));
        const bool exists = fs::exists(nextFile);
        if (!ready)
        {
            assignment = nextAssignment;
            candidate = assignment.hudID;
        }
        if (!exists && nextAssignment.hudID != scene)
        {
            throw std::runtime_error("Missing shared HUD. Assign another HUD or choose Scene Default.");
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
        status = original.empty() ? "Add a slot to create this HUD." : "";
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
        throw std::runtime_error("No HUD loaded");
    }
    if (LoadHudAssignment(assetRoot, scene).source != assignment.source)
    {
        throw std::runtime_error("Scene HUD changed on disk. Reload before saving.");
    }
    SaveHudLayout(file, hud, original);
    original = Read(file);
    baseline = hud;
    failed = false;
    status = "HUD saved.";
}

} // namespace toy::kit::gear
