#include "KitScene/SceneDefinitionResolver.h"
#include "KitCore/Project/ProjectDefaultsJson.h"
#include "KitEvent/EventDocument.h"
#include "KitWorld/Object/ObjectJson.h"
#include "KitWorld/Capture/SceneCaptureJson.h"
#include "KitWorld/Particle/ParticleJson.h"
#include "KitScenario/Phase/PhaseJson.h"
#include "KitScenario/ScenarioJson.h"
#include <algorithm>
#include "KitGameplay/Spawn/SpawnDifficultyJson.h"
#include "KitStudio/Asset/AssetReferences.h"
#include "KitWorld/Terrain/TerrainJson.h"
#include "KitUI/HUD/HudJson.h"
#include "Utils/Log.h"
#include <set>

namespace toy::kit {

SceneDefinitionResolver::SceneDefinitionResolver(DefinitionPaths mounted, std::string sceneID)
    : paths(std::move(mounted)), id(std::move(sceneID))
{
}

ProjectDefaults SceneDefinitionResolver::StandaloneDefaults(EventRegistry& events) const
{
    auto defaults = LoadProjectDefaults(paths);
    RegisterProjectEvents(events, paths);
    return defaults;
}

ParticleCatalog SceneDefinitionResolver::Particles(SceneLayoutReferences& references) const
{
    references.particles.clear();
    auto catalog = ReadParticleCatalog(paths, [&](const auto& key, const auto& file, const auto& error) {
        references.particles[key] = {file, {}, error};
    });
    for (const auto& [key, definition] : catalog)
    {
        references.particles[key] = {{}, {definition.texture}, {}};
    }
    return catalog;
}

std::optional<EnvironmentDocument> SceneDefinitionResolver::Environment() const
{
    return LoadSceneEnvironment(paths, id);
}

std::vector<EnvironmentDocument> SceneDefinitionResolver::EnvironmentPresets() const
{
    return EnvironmentDocument::LoadPresets(paths, id);
}

SceneAudioDocument SceneDefinitionResolver::Audio() const
{
    return LoadSceneAudio(paths, id);
}

ScenarioCatalog SceneDefinitionResolver::Scenarios() const
{
    ScenarioCatalog catalog;
    if (!paths.Enabled())
    {
        return catalog;
    }
    try
    {
        auto resolved = ReadScenarios(paths);
        for (const auto& entry : resolved.files)
        {
            if (!entry.error.empty())
            {
                toy::LogError("%s [%s]: %s", entry.file.string().c_str(), entry.id.c_str(), entry.error.c_str());
            }
        }
        for (auto& [id, scenario] : resolved.definitions)
        {
            catalog.Register(std::move(scenario));
        }
    }
    catch (const std::exception& e) { toy::LogWarn("[Scenarios] %s", e.what()); }
    return catalog;
}

namespace {
SpawnDifficultyDesc ResolveDifficulty(const DefinitionPaths& paths, const SceneLayoutDesc* layout,
                                      const std::optional<SpawnDifficultyDesc>& code)
{
    if (code)
    {
        return *code;
    }
    if (!layout || layout->spawners.empty() || !paths.Enabled())
    {
        return {};
    }
    const auto file = paths.Source(DefinitionPaths::Difficulty());
    try
    {
        const auto settings = LoadSpawnDifficulty(file);
        if (settings.source)
        {
            return settings.Selected();
        }
    }
    catch (const std::exception& e)
    {
        toy::LogWarn("[Difficulty] %s: %s", file.string().c_str(), e.what());
    }
    return {};
}
}

std::optional<SceneLayoutDocument> SceneDefinitionResolver::ResolveWorld(SceneDefinitions& definitions,
                                           const std::optional<SpawnDifficultyDesc>& code) const
{
    std::optional<SceneLayoutDocument> document;
    // C++ 定義にエラーがある場合もファイルで上書きしない。
    const auto file = paths.Source(DefinitionPaths::ScenePath(id, DefinitionPaths::SceneFile::Layout));
    if (!definitions.layout && definitions.layoutError.empty() && !file.empty())
    {
        document = OpenSceneLayout(file.string(), definitions.layoutError);
        if (document)
        {
            definitions.layout = document->desc;
        }
        definitions.newLayout = document && document->isNew;
        definitions.layoutPath = file.string();
    }
    definitions.difficulty = ResolveDifficulty(paths, definitions.layout ? &*definitions.layout : nullptr, code);
    return document;
}

ResolvedSceneCharacters SceneDefinitionResolver::Characters(std::shared_ptr<const ParticleCatalog> particles,
    SceneLayoutReferences& references, const std::map<std::string, CharacterDesc>& players,
    const std::function<bool(const std::string&)>& registered,
    const std::function<void(runtime::CharacterRegistry&)>& configure) const
{
    ResolvedSceneCharacters result;
    references.characters.clear();
    if (paths.Enabled())
    {
        result.catalog = character::ScanCharacters(paths, [&](const auto& key, const auto& file, const auto& error) {
            references.characters[key] = {file, {}, error};
        });
    }

    auto definitions = std::make_shared<runtime::CharacterDefinitions>(paths, std::move(particles));
    auto resolve = [&](const std::string& key, const CharacterDesc& data) {
        try
        {
            character::ValidateSlotSources(data, [&](const auto& source) {
                // 配置と Object は他のシーンにも属し得る。プロジェクトでの保存時に照合する。
                if (source.kind == SourceKind::Placement || source.id.starts_with("Object/"))
                {
                    return true;
                }
                const auto it = result.catalog.find(source.id);
                return players.contains(source.id) || registered(source.id) ||
                       (it != result.catalog.end() && it->second.role != CharacterRole::None);
            });
            auto resolver = runtime::CharacterResolver::ForRuntime(paths, data, definitions);
            if (data.role == CharacterRole::NPC || data.role == CharacterRole::Player)
            {
                configure(resolver.registry);
            }
            result.templates.emplace(key, runtime::ResolveCharacterTemplate(std::move(resolver), data));
        }
        catch (const std::exception& e)
        {
            references.characters[key].error = e.what();
            toy::LogError("Character %s: %s", key.c_str(), e.what());
        }
    };

    for (const auto& [key, data] : players)
    {
        result.players.emplace(key, character::CharacterEntry{data.name, data.role, {}, data.combat.has_value(), data});
    }
    for (const auto& [key, entry] : result.catalog)
    {
        references.AddCharacter(entry.path.generic_string(), entry.data);
        if (players.contains(key))
        {
            continue;
        }
        if (entry.role == CharacterRole::Player)
        {
            result.players.emplace(key, entry);
            continue;
        }
        if (entry.role == CharacterRole::None || registered(key))
        {
            continue;
        }
        // 編集中の不完全な定義も一覧に残す。生成時にファイルへ戻らない。
        result.automaticNames.emplace(key, entry.name);
        resolve(key, entry.data);
    }
    for (const auto& [key, entry] : result.players)
    {
        resolve(key, entry.data);
    }
    return result;
}

SceneLayoutAssets SceneDefinitionResolver::LayoutAssets(const SceneLayoutDesc& layout,
    SceneLayoutReferences& references, const std::map<std::string, SceneCaptureDesc>& registered) const
{
    SceneLayoutAssets result;
    for (const auto& key : layout.capturePresets)
    {
        if (registered.contains(key))
        {
            continue;
        }
        try { result.captures.push_back(LoadCapture(paths, key)); }
        catch (const std::exception& e) { toy::LogWarn("[Scene] %s", e.what()); }
    }
    result.terrains = Terrains(layout.grounds, references.terrains);
    return result;
}

std::map<std::string, TerrainDesc> SceneDefinitionResolver::Terrains(
    std::span<const GroundDesc> grounds, SceneLayoutReferences::Entries& entries) const
{
    std::map<std::string, TerrainDesc> result;
    std::set<std::string> visited;
    for (const auto& ground : grounds)
    {
        const auto& key = ground.terrain;
        if (key.empty() || !visited.insert(key).second)
        {
            continue;
        }
        auto& entry = entries[key];
        entry = {key, {}, {}};
        try
        {
            if (!DefinitionPaths::ValidTerrainPath(key))
            {
                throw std::invalid_argument("Invalid terrain path");
            }
            auto terrain = ReadTerrain(paths, paths.Resolve(key));
            entry.assets.push_back(terrain.texture);
            result.emplace(key, std::move(terrain));
        }
        catch (const std::exception& ex)
        {
            entry.error = ex.what();
            LogError("Terrain %s: %s", key.c_str(), ex.what());
        }
    }
    return result;
}

SceneObjects SceneDefinitionResolver::Objects(const ParticleCatalog& particles, SceneLayoutReferences& references,
                                              const std::function<bool(const std::string&)>& registered) const
{
    SceneObjects result;
    references.objects.clear();
    if (!paths.Enabled())
    {
        return result;
    }
    const DefinitionFiles objects(paths, DefinitionPaths::Objects);
    for (const auto& [key, file] : objects.Entries())
    {
        const auto type = "Object/" + key;
        if (registered(type))
        {
            continue;
        }
        try
        {
            auto resolved = ResolveObject(particles, ReadProjectObject(paths, paths.JsonSource(DefinitionPaths::Objects, objects.Require(key))));
            const auto& desc = resolved.desc;
            auto& entry = references.objects[key];
            entry = {file, {desc.model, desc.texture, desc.sound}, {}};
            for (const auto& [name, particle] : resolved.particles)
            {
                entry.assets.push_back(particle.texture);
            }
            result.objects.emplace(type, std::move(resolved));
        }
        catch (const std::exception& e)
        {
            references.objects[key] = {file, {}, e.what()};
            toy::LogError("%s: %s", file.c_str(), e.what());
        }
    }
    result.meshes = paths.Meshes(DefinitionPaths::Objects);
    return result;
}

std::optional<PhaseDesc> SceneDefinitionResolver::Phases(std::optional<PhaseDesc> code,
    const SceneLayoutDesc* layout, const EventRegistry& events, const ScenarioResolver& scenarios) const
{
    const auto file = code ? std::filesystem::path{} : paths.Source(DefinitionPaths::ScenePath(id, DefinitionPaths::SceneFile::Phases));
    try
    {
        if (!code)
        {
            code = LoadPhases(file);
            if (!code)
            {
                return std::nullopt;
            }
        }
        std::vector<std::string> spawners, npcs;
        if (layout)
        {
            for (const auto& item : layout->spawners)
            {
                if (!item.points.empty())
                {
                    spawners.push_back(item.id);
                }
            }
            for (const auto& item : layout->npcs)
            {
                npcs.push_back(item.targetId);
            }
        }
        code->ValidateDependencies(events, spawners, npcs, scenarios);
    }
    catch (const std::exception& e)
    {
        throw std::runtime_error((file.empty() ? "SetPhases" : file.string()) + ": " + e.what());
    }
    return code;
}

std::optional<HudLayoutDesc> SceneDefinitionResolver::Hud(const std::optional<HudLayoutDesc>& code,
                                                           SceneDiagnostics& report) const
{
    try
    {
        if (code)
        {
            report.hudFile = code->id + " (C++ HUD)";
            return *code;
        }
        if (!DefinitionPaths::ValidId(id) || !paths.Enabled())
        {
            return HudLayoutDesc{};
        }
        report.hudFile = paths.Source(DefinitionPaths::ScenePath(id, DefinitionPaths::SceneFile::HudAssignment)).string();
        const auto assignment = LoadHudAssignment(paths, id);
        report.hudFile = assignment.layoutPath.string();
        return ReadAssignedHud(assignment).layout;
    }
    catch (const std::exception& e)
    {
        report.Report(report.hudFile, id, e.what());
        return std::nullopt;
    }
}

} // namespace toy::kit
