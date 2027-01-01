#include "KitCharacter/Behavior/BehaviorIndex.h"
#include "KitCharacter/Behavior/StateGraphJson.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "KitCharacter/Asset/CharacterResolver.h"

namespace toy::kit::runtime {
namespace fs = std::filesystem;

void ValidateBehaviorDraft(const CharacterRegistry& registry, const EventRegistry& events,
                           const CharacterDesc& actor, const StateGraph& graph)
{
    ValidateCharacterGraph(registry, actor, graph);
    ValidateSceneSlots(actor.sceneSlots, &events);
    ValidateEventReferences(events, graph);
}

void BehaviorIndex::Validate(const DefinitionPaths& paths, const EventRegistry& events, const CharacterDesc& c, const StateGraph& d) const
{
    try
    {
        const auto registry = CharacterResolver::ForProject(paths, c).registry;
        ValidateBehaviorDraft(registry, events, c, d);
        for (const auto& state : d.states)
        {
            const auto& spec = registry.behaviors.at(state.behavior);
            const auto& script = spec.script;
            if (!script.empty() && !fs::is_regular_file(ResolveScriptPath(paths, spec)))
            {
                throw std::runtime_error(state.id + ": missing " + script);
            }
        }
    }
    catch (const std::exception& e)
    {
        throw std::runtime_error(c.id + " / " + d.id + ": " + e.what());
    }
}

void BehaviorIndex::Refresh(const DefinitionPaths& paths, const EventRegistry& events)
{
    *this = {};
    const BehaviorProject files(paths);
    slotSources = toy::kit::character::ReadSlotSources(paths);
    auto catalog = files.Scan();
    definitions = std::move(catalog.definitions);
    issues = std::move(catalog.issues);
    // 同名 JSON があっても C++ が構造を所有する。
    try
    {
        const auto registry = CharacterResolver::ForProject(paths, {}).registry;
        status = registry.status;
        assignments = registry.assignments;
        for (const auto& [id, graph] : registry.nativeGraphs)
        {
            if (catalog.found.contains(id))
            {
                issues.push_back(id + ": the StateGraphs JSON with the same name as a C++ original is not used.");
            }
            definitions.insert_or_assign(id, graph);
            nativeOnly.insert(id);
        }
    }
    catch (const std::exception& e)
    {
        issues.push_back(e.what());
    }
    if (!fs::is_directory(paths.Directory(DefinitionPaths::Characters)))
    {
        return;
    }
    for (const auto& logical : paths.Files(DefinitionPaths::Characters, {".json"}))
    {
        const auto file = paths.Source(logical);
        try
        {
            paths.RequireJsonFile(toy::kit::DefinitionPaths::Characters, file, file.stem().string());
            auto c = toy::kit::character::ReadCharacter(file);
            if (file.stem() != c.id || !characters.emplace(c.id, c).second)
            {
                throw std::runtime_error("Duplicate or mismatched character ID: " + c.id);
            }
            const auto& id = Id(c);
            if (c.role == CharacterRole::None && id.empty())
            {
                continue; // 編集用の定義は行動グラフの割り当て前でも保存できる。
            }
            users[id].push_back(c.id);
            if (!definitions.contains(id))
            {
                throw std::runtime_error(c.id + ": missing State Machine " + id);
            }
            if (nativeOnly.contains(id))
            {
                personal.emplace(c.id, files.Effective(definitions.at(id), c.id));
            }
            Validate(paths, events, c, Effective(c));
        }
        catch (const std::exception& e)
        {
            issues.push_back(file.filename().string() + ": " + e.what());
        }
    }
}

void BehaviorIndex::Save(const DefinitionPaths& paths, const EventRegistry& events, const StateGraph& d, bool overwrite)
{
    toy::kit::ValidateEventReferences(events, d);
    const auto original = overwrite ? std::optional{definitions.at(d.id)} : std::nullopt;
    Refresh(paths, events);
    if (nativeOnly.contains(d.id))
    {
        throw std::runtime_error("C++ StateGraph is read-only: " + d.id);
    }
    if (overwrite != definitions.contains(d.id))
    {
        throw std::runtime_error("Definition changed or duplicate ID: " + d.id);
    }
    for (const auto& id : users[d.id])
    {
        Validate(paths, events, characters.at(id), d);
    }
    WriteDefinition(paths, d, original ? &*original : nullptr);
    Refresh(paths, events);
}

} // namespace toy::kit::runtime
