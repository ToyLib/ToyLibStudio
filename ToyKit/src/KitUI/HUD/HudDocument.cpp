#include "KitUI/HUD/HudDocument.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "../../KitStudio/Document/FileChanges.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include <set>
#include <algorithm>

namespace toy::kit {
namespace fs = std::filesystem;

void HudDocument::Reload()
{
    auto next = LoadHudAssignment(root, scene);
    // 初回に共有先が壊れていても、別の HUD に割り当て直せるようにする。
    if (file.empty())
    {
        assignment = next;
    }
    auto loaded = ReadAssignedHud(next);
    if (loaded.source.empty())
    {
        loaded.layout.id = scene;
    }
    file = next.layoutPath;
    assignment = std::move(next);
    source = std::move(loaded.source);
    baseline = std::move(loaded.layout);
}

void HudDocument::Save(const HudLayoutDesc& layout)
{
    if (file.empty())
    {
        throw std::runtime_error("No HUD loaded");
    }
    const auto current = LoadHudAssignment(root, scene);
    if (current.path != assignment.path || current.source != assignment.source ||
        current.layoutPath != file)
    {
        throw std::runtime_error("Scene HUD changed on disk. Reload before saving.");
    }
    if (root.HudDestination(layout.id) != file)
    {
        throw std::runtime_error("Invalid HUD destination");
    }
    SaveHudLayout(root, layout, source);
    source = detail::ReadSourceFile(file);
    baseline = layout;
}

void HudDocument::Assign(const std::string& hudID)
{
    SaveHudAssignment(root, scene, assignment, hudID);
}

std::vector<std::string> HudDocument::CharacterIds() const
{
    std::set<std::string> ids;
    for (const auto& file : root.Files(DefinitionPaths::Characters, {".json"}))
    {
        try
        {
            ids.insert(character::ReadCharacter(root.JsonSource(DefinitionPaths::Characters, file)).id);
        }
        catch (const std::exception&)
        {
            // 編集中の定義は候補から外す。既存の割り当ては消さない。
        }
    }
    return {ids.begin(), ids.end()};
}

std::vector<std::string> HudDocument::AssignedScenes() const
{
    std::set<std::string> ids{scene};
    std::error_code ec;
    for (fs::directory_iterator it(root.Directory(DefinitionPaths::Scenes), ec), end; !ec && it != end; it.increment(ec))
    {
        const auto id = it->path().filename().string();
        if (!DefinitionPaths::ValidId(id) || !it->is_directory(ec))
        {
            continue;
        }
        try
        {
            if (LoadHudAssignment(root, id).hudID == Id())
            {
                ids.insert(id);
            }
        }
        catch (const std::exception&)
        {
            // 別シーンの割り当て破損で編集中の HUD を開けなくしない。
        }
    }
    return {ids.begin(), ids.end()};
}

std::vector<std::string> HudDocument::PlayerResources() const
{
    std::set<std::string> ids;
    for (const auto& path : root.Files(DefinitionPaths::Characters, {".json"}))
    {
        try
        {
            const auto player = character::ReadCharacter(root.JsonSource(DefinitionPaths::Characters, path));
            if (player.role != CharacterRole::Player)
            {
                continue;
            }
            for (const auto& [id, desc] : player.resources)
            {
                ids.insert(id);
            }
        }
        catch (const std::exception&)
        {
            // 編集途中のキャラクターがあっても他の候補は表示する。
        }
    }
    return {ids.begin(), ids.end()};
}

std::vector<std::string> HudDocument::AvailableHuds() const
{
    std::vector<std::string> ids;
    std::error_code ec;
    const auto dir = root.Directory(DefinitionPaths::HUDs);
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
    {
        const auto& path = it->path();
        const auto id = path.stem().string();
        if (path.extension() == ".json" && id != scene && DefinitionPaths::ValidId(id) && it->is_regular_file(ec))
        {
            ids.push_back(id);
        }
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}
} // namespace toy::kit
