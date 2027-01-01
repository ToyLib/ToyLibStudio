#include "KitScene/SceneDiagnostics.h"
#include "KitCore/DefinitionPaths.h"
#include "KitCharacter/Definition/CharacterDesc.h"
#include <algorithm>

namespace toy::kit {
namespace {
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
    if (!std::filesystem::is_regular_file(paths.Resolve(path), ec))
    {
        Report(file, id, "missing asset: " + path);
    }
}

void SceneLayoutReferences::AddCharacter(const std::string& file, const CharacterDesc& data)
{
    characters[data.id] = {file, {data.model, data.appearance.candidateTexture,
                                  data.appearance.lockedTexture, data.footstepSound}, {}};
}

void SceneDiagnostics::CheckLayout(const SceneLayoutDesc& scene, const SceneLayoutReferences& references)
{
    auto check = [&](const SceneLayoutReferences::Entries& entries, const std::string& id) {
        const auto it = entries.find(id);
        if (it == entries.end())
        {
            return; // C++ 登録と未登録 ID は IScene が検査する。
        }
        const auto& entry = it->second;
        const auto& file = entry.file.empty() ? layoutFile : entry.file;
        if (!entry.error.empty())
        {
            Report(file, id, entry.error);
        }
        for (const auto& asset : entry.assets)
        {
            Asset(file, id, asset);
        }
    };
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
            Asset(layoutFile, id, ground.model);
        }
        else if (!references.terrains.contains(ground.terrain))
        {
            Report(layoutFile, id, "Unresolved terrain: " + ground.terrain);
        }
        else
        {
            check(references.terrains, ground.terrain);
        }
    }
    if (scene.player)
    {
        check(references.characters, scene.player->type);
    }
    for (const auto& item : scene.npcs)
    {
        check(references.characters, item.type);
    }
    for (const auto& item : scene.companions)
    {
        check(references.characters, item.type);
    }
    for (const auto& item : scene.spawners)
    {
        check(references.characters, item.type);
    }
    for (const auto& item : scene.particles)
    {
        check(references.particles, item.type);
    }
    for (const auto& item : scene.staticObjects)
    {
        if (item.type.starts_with("Object/"))
        {
            check(references.objects, item.type.substr(7));
        }
        else if (DefinitionPaths::IsSharedAsset(item.type))
        {
            Asset(layoutFile, item.type, item.type);
        }
    }
}

void SceneDiagnostics::CheckHud(const HudLayoutDesc& hud, const HudBindings& bindings)
{
    Asset(hudFile, "lockOnMarkers.candidate", hud.lockOnMarkers.candidate);
    Asset(hudFile, "lockOnMarkers.locked", hud.lockOnMarkers.locked);
    for (const auto& [id, style] : hud.nameBoards.styles)
    {
        Asset(hudFile, id, style.font);
    }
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
        if (!StandardHud::Find(id))
        {
            RequireWidget(hud, id, HudSlotType::Text);
        }
    }
}

void SceneDiagnostics::RequireWidget(const HudLayoutDesc& hud, const std::string& id, HudSlotType type)
{
    const auto* slot = hud.Find(id);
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
