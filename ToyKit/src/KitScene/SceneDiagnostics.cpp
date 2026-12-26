#include "KitObject/ObjectJson.h"
#include "KitParticle/ParticleJson.h"
#include "KitStudio/AssetReferences.h"
#include "KitCore/ProjectPaths.h"
#include "KitTerrain/TerrainJson.h"
#include "KitScene/SceneDiagnostics.h"
#include "KitCore/DefinitionPaths.h"
#include "KitCharacter/CharacterFile.h"
#include "KitCharacter/CharacterResolver.h"
#include "KitObject/ObjectDesc.h"
#include <algorithm>
#include <set>

namespace toy::kit {
namespace {
const HudSlotDesc* FindSlot(const std::vector<HudSlotDesc>& slots, const std::string& id)
{
    for (const auto& slot : slots)
    {
        if (slot.id == id)
        {
            return &slot;
        }
        if (auto* found = FindSlot(slot.children, id))
        {
            return found;
        }
    }
    return nullptr;
}

std::string WrongType(HudSlotType expected, HudSlotType actual)
{
    return std::string("expected ") + HudSlotTypeName(expected) + ", got " + HudSlotTypeName(actual);
}
}

void SceneDiagnostics::Report(const std::string& file, const std::string& id, const std::string& reason)
{
    auto issue = file + " [" + id + "] " + reason;
    if (std::find(issues.begin(), issues.end(), issue) == issues.end())
    {
        issues.push_back(std::move(issue));
    }
}

void SceneDiagnostics::Asset(const std::string& file, const std::string& id, const std::string& path)
{
    if (path.empty())
    {
        return;
    }
    std::error_code ec;
    if (!std::filesystem::is_regular_file(DefinitionPaths(assets).Resolve(path), ec))
    {
        Report(file, id, "missing asset: " + path);
    }
}

// 配置データ内の参照を検査し、問題のある配置をエディターから特定できるようにする。
void SceneDiagnostics::CheckLayout(const SceneLayoutDesc& scene)
{
    if (scene.background2D.enabled)
    {
        Asset(layoutFile, "background2D.texture", scene.background2D.texture);
    }
    for (size_t i = 0; i < scene.grounds.size(); ++i)
    {
        const auto& ground = scene.grounds[i];
        const auto id = "ground[" + std::to_string(i) + "]";
        if (ground.terrain.empty())
        {
            Asset(layoutFile,id,ground.model);
        }
        else
        {
            try
            {
                const auto terrain = ReadTerrain(DefinitionPaths(assets).Resolve(ground.terrain));
                Asset(ground.terrain,"material.texture",terrain.texture);
            }
            catch (const std::exception& ex)
            {
                Report(layoutFile,id,ex.what());
            }
        }
    }

    std::set<std::string> characters, objects, particles;
    if (scene.player)
    {
        characters.insert(scene.player->type);
    }
    for (const auto& item : scene.npcs)
    {
        characters.insert(item.type);
    }
    for (const auto& item : scene.companions)
    {
        characters.insert(item.type);
    }
    for (const auto& item : scene.spawners)
    {
        characters.insert(item.type);
    }
    for (const auto& item : scene.particles)
    {
        particles.insert(item.type);
    }
    for (const auto& item : scene.staticObjects)
    {
        if (item.type.starts_with("Object/"))
        {
            objects.insert(item.type.substr(7));
        }
        else if (item.type.starts_with(std::string(DefinitionPaths::Root) + "/") || item.type.starts_with("ToyKit/"))
        {
            Asset(layoutFile, item.type, item.type);
        }
    }

    // C++ 登録も可能なため定義のない ID はシーンの登録一覧と照合する。
    const DefinitionPaths paths(assets);
    if (!paths.Enabled())
    {
        return;
    }

    auto definitions = [&](const char* folder, const auto& ids, auto inspect) {
        if (ids.empty())
        {
            return;
        }
        for (const auto& file : paths.Files(folder, {".json"}))
        {
            const auto id = std::filesystem::path(file).stem().string();
            if (!ids.contains(id))
            {
                continue;
            }
            try
            {
                inspect(file, id);
            }
            catch (const std::exception& e)
            {
                Report(file, id, e.what());
            }
        }
    };
    definitions(DefinitionPaths::Characters, characters, [&](const auto& file, const auto& id) {
        const auto c = character::ReadCharacter(DefinitionPaths(assets).Resolve(file));
        const auto graph = DefinitionPaths::Graph(c.stateGraph).generic_string();
        if (c.stateGraph.empty() || !std::filesystem::is_regular_file(DefinitionPaths(assets).Resolve(graph)))
        {
            const auto registry = runtime::CharacterResolver::ForRuntime(assets, c).registry;
            const auto machine = registry.GraphId(c);
            if (!registry.nativeGraphs.contains(machine))
            {
                Asset(file, id, graph);
            }
        }
        Asset(file, id, c.model);
        Asset(file, id, c.appearance.font);
        Asset(file, id, c.appearance.candidateTexture);
        Asset(file, id, c.appearance.lockedTexture);
        Asset(file, id, c.footstepSound);
    });
    // オブジェクトは C++ で登録されることもある。ファイルがある場合は ID の重複も検査する。
    if (!objects.empty())
    {
        const DefinitionFiles files(paths, DefinitionPaths::Objects);
        for (const auto& id : objects)
        {
            if (!files.Entries().contains(id)) continue;
            try
            {
                ValidateReferences(paths, ReadObject(paths.Resolve(files.Require(id))));
            }
            catch (const std::exception& e) { Report(files.Entries().at(id), id, e.what()); }
        }
    }
    if (!particles.empty())
    {
        const DefinitionFiles files(paths, DefinitionPaths::Particles);
        for (const auto& id : particles)
        {
            try
            {
                ValidateReferences(paths, ReadParticle(paths.Resolve(files.Require(id))));
            }
            catch (const std::exception& e) { Report(layoutFile, id, e.what()); }
        }
    }
}

void SceneDiagnostics::CheckHud(const HudLayoutDesc& hud, const HudBindings& bindings)
{
    auto visit = [&](auto& self, const std::vector<HudSlotDesc>& slots) -> void {
        for (const auto& slot : slots)
        {
            if (const auto type = bindings.ManualType(slot.id); type && *type != slot.type)
            {
                Report(hudFile, slot.id, WrongType(*type, slot.type));
            }
            if (slot.widget && slot.type != HudSlotType::Panel)
            {
                Asset(hudFile, slot.id, slot.widget->font);
            }
            Asset(hudFile, slot.id, slot.texture);
            self(self, slot.children);
        }
    };
    visit(visit, hud.slots);
    for (const auto& [id, binding] : bindings.values)
    {
        RequireWidget(hud, id, binding.type);
    }
    for (const auto& [id, condition] : bindings.textConditions)
    {
        RequireWidget(hud, id, HudSlotType::Text);
    }
}

void SceneDiagnostics::RequireWidget(const HudLayoutDesc& hud, const std::string& id, HudSlotType type)
{
    const auto* slot = FindSlot(hud.slots, id);
    if (!slot)
    {
        Report(hudFile, id, "missing HUD slot");
    }
    else if (slot->type != type)
    {
        Report(hudFile, id, WrongType(type, slot->type));
    }
    else if (!slot->widget)
    {
        Report(hudFile, id, "enable Create widget");
    }
}

} // namespace toy::kit
