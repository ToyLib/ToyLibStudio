#include "KitStudio/BehaviorDraft.h"
#include "KitCharacter/Behavior/LuaActions.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "KitCore/LuaSourceCache.h"
#include "KitScript/LuaEngine.h"

namespace toy::kit::runtime {
namespace fs = std::filesystem;
using character::ValidId;

void BehaviorDraft::Apply(CharacterRegistry& registry) const
{
    for (const auto& [id, spec] : scripts)
    {
        if (registry.behaviors.contains(id) && !originals.contains(id))
        {
            throw std::runtime_error("Behavior ID already exists: " + id);
        }
        registry.behaviors[id] = spec;
    }
}

std::string BehaviorDraft::Name(const DefinitionPaths& paths, std::string base) const
{
    while (base.find("__") != std::string::npos)
    {
        base.erase(base.find("__"), 1);
    }
    if (!ValidId(base))
    {
        throw std::invalid_argument("Invalid Behavior ID: " + base);
    }
    const BehaviorProject files(paths);
    for (int n = 1; ; ++n)
    {
        const auto name = n == 1 ? base : base + std::to_string(n);
        const auto id = paths.GameRoot().filename().string() + "." + name;
        if (!scripts.contains(id) && files.NameAvailable(name))
        {
            return name;
        }
    }
}

std::string BehaviorDraft::Add(const DefinitionPaths& paths, const std::string& name, Spec spec, std::string source)
{
    if (!ValidId(name) || Name(paths, name) != name)
    {
        throw std::invalid_argument("Invalid or duplicate Lua name: " + name);
    }
    const auto id = paths.GameRoot().filename().string() + "." + name;
    spec.preset = spec.catalogOnly = false;
    spec.library = {};
    spec.create = {};
    spec.script = toy::kit::DefinitionPaths::LuaFile(name);
    spec.requiredActions = ScanActions(source).ids;
    spec.draftSource = std::move(source);
    scripts.emplace(id, std::move(spec));
    return id;
}

std::string BehaviorDraft::Copy(const DefinitionPaths& paths, const std::string& name,
                                const CharacterResolver& resolver, const std::string& id)
{
    auto spec = resolver.registry.behaviors.at(id);
    if (spec.script.empty())
    {
        throw std::invalid_argument("Missing Lua: " + id);
    }
    std::string text = *resolver.ResolveScript(spec).source;
    // Older behaviors may start with a local module import. Embed the module in
    // the copy so editing an existing helper does not change the new character.
    const std::string call = " = require(\"";
    const auto end = text.find('\n');
    const auto line = text.substr(0, end);
    const auto pos = line.find(call);
    if (line.starts_with("local ") && pos != std::string::npos && line.ends_with("\")"))
    {
        const auto start = pos + call.size();
        const auto module = line.substr(start, line.size() - start - 2);
        // 標準 Utility は複製先でも共通のルートを参照する。ローカルの補助関数だけを展開する。
        if (!module.starts_with("ToyKit.Utilities.") && ValidId(module))
        {
            const auto body = ReadScript(resolver.paths, toy::kit::DefinitionPaths::LuaFile(module));
            text.replace(pos, line.size() - pos, " = (function()\n" + body + "\nend)()");
        }
    }
    return Add(paths, name, std::move(spec), std::move(text));
}

void BehaviorDraft::Edit(const std::string& id, Spec spec, const std::string& original, const std::string& source)
{
    if (spec.preset || spec.script.empty())
    {
        throw std::invalid_argument("Read-only Behavior: " + id);
    }
    if (!scripts.contains(id))
    {
        originals.emplace(id, original);
        originalActions.emplace(id, spec.requiredActions);
    }
    if (originals.contains(id) && originals.at(id) == source)
    {
        scripts.erase(id);
        originals.erase(id);
        originalActions.erase(id);
        return;
    }
    spec.requiredActions = ScanActions(source).ids;
    spec.draftSource = source;
    scripts[id] = std::move(spec);
}

// 共有中の振る舞いを必要に応じて複製し、参照先から順に保存する。途中で失敗した場合は作成・更新したファイルの復元を試みる。
void BehaviorDraft::Save(const DefinitionPaths& paths, const EventRegistry& events, CharacterDesc& actor, StateGraph graph,
                         const StateGraph& baseline, const std::string& newGraph,
                         const fs::path& characterDirectory, const CharacterDesc* originalCharacter,
                         std::optional<bool> expectedNative) const
{
    const BehaviorProject files(paths);
    BehaviorIndex index;
    if (originalCharacter && !characterDirectory.empty())
    {
        const auto file = characterDirectory / DefinitionPaths::JsonFile(originalCharacter->id);
        paths.RequireJsonFile(DefinitionPaths::Characters, file, originalCharacter->id);
        if (character::ReadCharacter(file) != *originalCharacter)
        {
            throw BehaviorSaveError(BehaviorSaveError::Reason::CharacterChanged, "Character changed externally");
        }
    }
    index.Refresh(paths, events);
    const bool fresh = baseline.id.empty();
    const bool native = index.nativeOnly.contains(graph.id);
    if (expectedNative && native != *expectedNative)
    {
        throw std::runtime_error("State Graph source changed externally: " + graph.id);
    }
    const bool assigned = index.assignments.contains(actor.id);
    if (assigned && (index.Id(actor) != graph.id || fresh))
    {
        throw BehaviorSaveError(BehaviorSaveError::Reason::FixedAssignment, "The state machine is fixed by AssignTo in C++.");
    }
    if (native && !fresh && (!newGraph.empty() || !characterDirectory.empty() || graph.id != index.Id(actor)))
    {
        throw BehaviorSaveError(BehaviorSaveError::Reason::NativeGraph, "The C++ original cannot be copied or changed.");
    }
    if (!ValidId(actor.id))
    {
        throw std::invalid_argument("Invalid character ID");
    }
    if (!fresh && (native ? index.Effective(actor) : index.definitions.at(graph.id)) != baseline)
    {
        throw std::runtime_error("State Graph changed externally: " + graph.id);
    }

    auto data = actor;
    auto pending = *this;
    auto resolver = CharacterResolver::ForProject(paths, data);
    auto& registry = resolver.registry;
    for (const auto& [id, text] : originals)
    {
        const auto& spec = registry.behaviors.at(id);
        if (spec.requiredActions != originalActions.at(id) || spec.actionSlots != scripts.at(id).actionSlots)
        {
            throw std::runtime_error("Action declaration changed externally: " + id);
        }
        if (spec.script != scripts.at(id).script || ReadScript(paths, spec.script) != text)
        {
            throw std::runtime_error("Lua changed externally: " + id);
        }
    }
    for (auto& [id, spec] : pending.scripts)
    {
        spec.requiredActions = ScanActions(*spec.draftSource).ids;
    }
    pending.Apply(registry);
    const auto& owners = index.users[graph.id];
    const bool foreign = std::ranges::any_of(owners, [&](const auto& id) { return id != data.id; });
    const bool fork = fresh || (!native && foreign) || !newGraph.empty() || !characterDirectory.empty();
    if (fork)
    {
        const auto base = newGraph.empty() ? data.id : newGraph;
        if (!ValidId(base))
        {
            throw std::invalid_argument("Invalid graph name");
        }
        graph.id = base;
        if (newGraph.empty())
        {
            for (int n = 2; index.definitions.contains(graph.id); ++n)
            {
                graph.id = base + std::to_string(n);
            }
        }
        if (index.definitions.contains(graph.id))
        {
            throw std::runtime_error("Graph already exists: " + graph.id);
        }
    }
    data.stateGraph = graph.id;
    std::set<std::string> otherFiles;
    for (const auto& [id, other] : index.definitions)
    {
        if (id != graph.id)
        {
            for (const auto& row : other.states)
            {
                if (row.implementation == "Lua" && registry.behaviors.contains(row.behavior))
                {
                    otherFiles.insert(registry.behaviors.at(row.behavior).script);
                }
            }
        }
    }

    for (const auto& [owner, other] : index.personal)
    {
        if (owner != actor.id)
        {
            for (const auto& row : other.states)
            {
                if (row.implementation == "Lua" && registry.behaviors.contains(row.behavior))
                {
                    otherFiles.insert(registry.behaviors.at(row.behavior).script);
                }
            }
        }
    }

    std::set<std::string> used;
    for (auto& row : graph.states)
    {
        if (row.implementation != "Lua")
        {
            continue;
        }
        const auto& spec = registry.behaviors.at(row.behavior);
        if (spec.preset)
        {
            continue;
        }
        const bool staged = scripts.contains(row.behavior) && !originals.contains(row.behavior);
        // Only an actor's own Designer declaration can be edited in place.
        // Code-registered scripts have no JSON and may be shared by several graphs.
        bool copyOnEdit = false;
        if (originals.contains(row.behavior))
        {
            copyOnEdit = otherFiles.contains(spec.script) || !spec.script.starts_with(actor.id + "_") ||
                         !files.CanEditDeclaration(spec.script);
        }
        if (!staged && (fork || copyOnEdit))
        {
            const auto name = pending.Name(paths, data.id + "_" + row.id);
            row.behavior = pending.Copy(paths, name, resolver, row.behavior);
        }
        used.insert(row.behavior);
    }
    for (const auto& [id, spec] : pending.scripts)
    {
        if (!scripts.contains(id) && !registry.behaviors.emplace(id, spec).second)
        {
            throw std::runtime_error("Behavior ID already exists: " + id);
        }
    }
    ValidateCharacterGraph(registry, data, graph);
    BehaviorSave save{data, graph, fork ? nullptr : &index.definitions.at(graph.id),
                          native && !fork ? &baseline : nullptr, characterDirectory, originalCharacter, {}};
    for (const auto& id : used)
    {
        if (const auto it = pending.scripts.find(id); it != pending.scripts.end())
        {
            const auto& source = *it->second.draftSource;
            if (auto error = toy::kit::LuaEngine::CheckSyntax(source); !error.empty())
            {
                throw std::runtime_error(id + ": " + error);
            }
            const auto usage = ScanActions(source);
            for (const auto& slot : usage.slots)
            {
                if (!it->second.actionSlots.contains(slot))
                {
                    throw std::invalid_argument(id + ": unknown Action slot " + slot);
                }
            }
            if (!usage.dynamicSlotLines.empty())
            {
                throw std::invalid_argument(id + ": use a literal slot name in requestSlot");
            }
            if (!usage.dynamicLines.empty() && !usage.annotated)
            {
                throw BehaviorSaveError(BehaviorSaveError::Reason::DynamicAction,
                                        ": list dynamic action candidates with -- @action ID.",
                                        id + " L" + std::to_string(usage.dynamicLines.front()));
            }
            BehaviorEdit edit{{id, it->second}, std::nullopt};
            if (originals.contains(id))
            {
                edit.original = BehaviorEdit::Original{originals.at(id), originalActions.at(id)};
            }
            save.edits.push_back(std::move(edit));
        }
    }
    files.Save(save, [&] { index.Validate(paths, events, data, graph); });
    if (!save.nativeBaseline)
    {
        actor.stateGraph = graph.id;
    }
}

}
