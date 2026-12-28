#include "KitCore/LuaSourceCache.h"
#include "KitCharacter/Behavior/StateGraphJson.h"
#include "KitCharacter/Behavior/BehaviorJson.h"
#include "KitCore/DefinitionPaths.h"
#include "KitStudio/BehaviorProject.h"
#include "JsonDocument.h"
#include "FileChanges.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include <stdexcept>

namespace toy::kit::runtime {
namespace fs = std::filesystem;
namespace {
fs::path Script(const DefinitionPaths& paths, const std::string& script)
{
    const auto path = paths.BehaviorScript(script);
    if (path.empty() || script.starts_with(DefinitionPaths::GameBehaviorPrefix))
    {
        throw std::invalid_argument("Invalid editable script: " + script);
    }
    return path;
}

} // namespace

std::string ReadScript(const DefinitionPaths& paths, const std::string& script)
{
    return ReadLuaSource(paths.BehaviorScript(script));
}

void SaveScript(const DefinitionPaths& paths, const std::string& script, const std::string& source,
                const std::string* original)
{
    const auto file = paths.BehaviorScript(script);
    if (file.empty())
    {
        throw std::runtime_error("Invalid script path.");
    }
    if (original && detail::ReadSourceFile(file) != *original)
    {
        throw std::runtime_error("Lua changed externally: " + script);
    }
    WriteText(file, source, original != nullptr);
}

BehaviorCatalog BehaviorProject::Scan() const
{
    const auto dir = paths.SourceDirectory(DefinitionPaths::StateGraphs);
    BehaviorCatalog result;
    const auto files = fs::is_directory(dir) ? fs::recursive_directory_iterator(dir) : fs::recursive_directory_iterator{};
    for (const auto& file : files)
    {
        if (file.path().extension() != ".json")
        {
            continue;
        }
        const auto stem = file.path().stem().u8string();
        const std::string id(stem.begin(), stem.end());
        if (!result.found.insert(id).second)
        {
            result.issues.push_back("Duplicate behavior ID: " + id);
        }
        if (file.path().parent_path() != dir)
        {
            result.issues.push_back("Expected " + paths.Source(DefinitionPaths::Graph(id)).string() + ": " + file.path().string());
            continue;
        }
        try
        {
            result.definitions.emplace(id, ReadDefinition(paths.Source(DefinitionPaths::Graph(id))));
        }
        catch (const std::exception& e)
        {
            result.issues.push_back(id + ": " + e.what());
        }
    }
    return result;
}

bool BehaviorProject::NameAvailable(const std::string& name) const
{
    if (!character::ValidId(name))
    {
        return false;
    }
    auto file = Script(paths, DefinitionPaths::LuaFile(name));
    return !fs::exists(file) && !fs::exists(DefinitionPaths::BehaviorDeclaration(file));
}

bool BehaviorProject::CanEditDeclaration(const std::string& script) const
{
    if (script.starts_with(DefinitionPaths::GameBehaviorPrefix))
    {
        return false;
    }
    const auto path = DefinitionPaths::BehaviorDeclaration(Script(paths, script));
    return fs::is_regular_file(fs::symlink_status(path)) && !LoadBehaviorDeclaration(path).inherits;
}

fs::path BehaviorProject::Overrides(const std::string& actorId) const
{
    if (!character::ValidId(actorId))
    {
        throw std::invalid_argument("Invalid character ID");
    }
    return paths.Source(DefinitionPaths::Override(actorId));
}

StateGraph BehaviorProject::Effective(const StateGraph& original, const std::string& actorId) const
{
    return ApplyOverrides(original, Overrides(actorId));
}

void BehaviorProject::SaveGraph(const StateGraph& graph, const StateGraph* original) const
{
    WriteDefinition(paths, graph, original);
}

void BehaviorProject::Save(const BehaviorSave& save, const std::function<void()>& validate) const
{
    const auto& graph = save.graph;
    const auto& actor = save.actor;
    const auto overrides = Overrides(actor.id);
    std::optional<std::string> overrideSource;
    std::string patch;
    if (save.nativeBaseline)
    {
        if (!save.original || !save.characterDirectory.empty())
        {
            throw std::invalid_argument("Invalid native graph save");
        }
        paths.RequireDefinitionFile(DefinitionPaths::Override(actor.id));
        if (fs::exists(overrides))
        {
            overrideSource = detail::ReadSourceFile(overrides);
        }
        if (Effective(*save.original, actor.id) != *save.nativeBaseline)
        {
            throw std::runtime_error("Overrides changed externally: " + graph.id);
        }
        patch = BehaviorOverrides(*save.original, graph);
    }
    if (save.original && !save.characterDirectory.empty())
    {
        throw std::logic_error("Saving a character and graph requires a new graph");
    }

    std::vector<detail::FileChange> changes;
    changes.reserve(save.edits.size() * 2 + 1);
    try
    {
        for (const auto& edit : save.edits)
        {
            const auto& id = edit.declaration.id;
            const auto& spec = edit.declaration.spec;
            if (!spec.draftSource)
            {
                throw std::invalid_argument("Missing Lua source: " + id);
            }
            const auto lua = Script(paths, spec.script);
            const auto file = DefinitionPaths::BehaviorDeclaration(lua);
            if (!DefinitionPaths::IsFilePath(paths.DataRoot(), file))
            {
                throw std::runtime_error("Invalid behavior declaration destination");
            }
            SaveScript(paths, spec.script, *spec.draftSource, edit.original ? &edit.original->source : nullptr);
            changes.push_back({lua, edit.original ? std::optional{edit.original->source} : std::nullopt, *spec.draftSource});

            if (edit.original && spec.requiredActions == edit.original->actions)
            {
                continue;
            }
            std::optional<std::string> source;
            if (edit.original)
            {
                source = detail::ReadSourceFile(file);
            }
            const auto before = source;
            auto output = source ? UpdateBehaviorActions(*source, id, edit.original->actions, spec.requiredActions)
                                 : BehaviorDeclarationJson(edit.declaration);
            SaveJsonDocument(file, source, std::move(output), true);
            changes.push_back({file, before, detail::ReadSourceFile(file)});
        }
        validate();
        if (save.nativeBaseline)
        {
            paths.RequireDefinitionFile(DefinitionPaths::Override(actor.id));
            if (graph != *save.original)
            {
                SaveJsonDocument(overrides, overrideSource, std::move(patch), true);
            }
            else if (overrideSource)
            {
                if (detail::ReadSourceFile(overrides) != *overrideSource)
                {
                    throw std::runtime_error("Overrides changed externally: " + graph.id);
                }
                fs::remove(overrides);
            }
            return;
        }
        SaveGraph(graph, save.original);
        if (!save.characterDirectory.empty())
        {
            const auto file = paths.Source(DefinitionPaths::Graph(graph.id));
            changes.push_back({file, std::nullopt, detail::ReadSourceFile(file)});
            character::SaveCharacter(paths, save.characterDirectory, actor, save.originalCharacter);
        }
    }
    catch (...)
    {
        detail::RollbackFiles(paths, changes);
        throw;
    }
}
} // namespace toy::kit::runtime
