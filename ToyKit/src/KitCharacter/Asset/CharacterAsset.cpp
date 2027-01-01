#include "KitCore/Application/Icon.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "KitCharacter/Asset/CharacterAsset.h"

namespace toy::kit::runtime {

namespace {
using Scripts = std::map<std::string, ResolvedBehaviorScript>;

Scripts ResolveGraphScripts(const CharacterResolver& resolver, const StateGraph& graph)
{
    Scripts scripts;
    for (const auto& row : graph.states)
    {
        if (row.implementation == "Lua" && !scripts.contains(row.behavior))
        {
            scripts.emplace(row.behavior, resolver.ResolveScript(resolver.registry.behaviors.at(row.behavior)));
        }
    }
    return scripts;
}

std::unique_ptr<Behavior> CreateBehavior(const CharacterRegistry& registry,
    const character::StateDefinition& row, const std::string& actor, const Scripts& scripts)
{
    const auto& spec = registry.behaviors.at(row.behavior);
    if (row.implementation != "Lua")
    {
        return spec.create(registry.ResolveParameters(row));
    }
    const auto& script = scripts.at(row.behavior);
    auto lua = MakeLuaStateBehavior(script.file, actor + "/" + row.id, script.source,
                                    script.modules);
    lua->CaptureConsole(registry.console);
    return lua;
}

PreparedBehaviors Prepare(const CharacterRegistry& registry, const StateGraph& graph,
                          const std::string& actor, const Scripts& scripts, bool scriptsOnly)
{
    PreparedBehaviors result;
    for (const auto& row : graph.states)
    {
        if (scriptsOnly && row.implementation != "Lua")
        {
            continue;
        }
        auto behavior = CreateBehavior(registry, row, actor, scripts);
        if (!behavior)
        {
            throw std::runtime_error("Cannot create " + row.behavior);
        }
        if (auto error = behavior->PrepareEnter(); !error.empty())
        {
            throw std::runtime_error(row.id + ": " + error);
        }
        auto dependencies = registry.behaviors.at(row.behavior).ResolveActions(row.actionBindings);
        result.emplace(row.id, PreparedBehavior{std::move(dependencies.ids), std::move(behavior),
                                                std::move(dependencies.slots)});
    }
    return result;
}

SkillProjectiles ResolveSkills(CharacterDefinitions& definitions, const DefinitionPaths& paths, const CharacterDesc& data)
{
    SkillProjectiles result;
    for (const auto& action : data.ActionsOf<toy::kit::SkillDesc>())
    {
        RequireIcon(paths, action.icon);
        if (action.type == SkillType::Melee || result.contains(action.projectile))
        {
            continue;
        }
        result.emplace(action.projectile, definitions.Projectile(paths, action.projectile));
    }
    return result;
}
}

std::unique_ptr<Behavior> ResolveBehavior(const CharacterResolver& resolver,
                                          const character::StateDefinition& row, const std::string& actor)
{
    Scripts scripts;
    if (row.implementation == "Lua")
    {
        scripts.emplace(row.behavior, resolver.ResolveScript(resolver.registry.behaviors.at(row.behavior)));
    }
    return CreateBehavior(resolver.registry, row, actor, scripts);
}

PreparedBehaviors ResolveScripts(const CharacterResolver& resolver, const StateGraph& graph,
                                 const std::string& actor)
{
    return Prepare(resolver.registry, graph, actor, ResolveGraphScripts(resolver, graph), true);
}

CharacterTemplate ResolveCharacterTemplate(CharacterResolver resolver, const CharacterDesc& data, const StateGraph* draft)
{
    if (data.role == CharacterRole::None)
    {
        throw std::invalid_argument("Character runtime requires a role");
    }
    auto& registry = resolver.registry;
    registry.Standard(data);
    const auto id = registry.GraphId(data);
    const auto source = registry.nativeGraphs.find(id);
    const auto* native = source == registry.nativeGraphs.end() ? nullptr : &source->second;
    if (native && !character::ValidId(data.id))
    {
        throw std::invalid_argument("Invalid character ID");
    }
    std::filesystem::path path;
    try
    {
        auto& definitions = resolver.Definitions();
        const auto& paths = resolver.paths;
        const auto* selected = draft;
        if (!selected && paths.Enabled())
        {
            path = paths.Source(native ? DefinitionPaths::Override(data.id)
                                        : DefinitionPaths::Graph(id));
            selected = &definitions.Graph(path, native);
        }
        if (!selected && !native)
        {
            throw std::invalid_argument("Missing definitions mount for StateGraph " + id);
        }
        const auto& definition = selected ? *selected : *native;
        ValidateCharacterGraph(registry, data, definition);
        if (auto reason = registry.UnlinkedDependency(definition); !reason.empty())
        {
            throw std::invalid_argument(reason);
        }
        if (data.role == CharacterRole::Player && registry.skillProjectiles)
        {
            registry.skillProjectiles = ResolveSkills(definitions, paths, data);
        }
        if (data.FindAction<ProjectileAttackDesc>())
        {
            const auto& id = data.FindAction<ProjectileAttackDesc>()->projectile;
            registry.skillProjectiles.emplace().emplace(id, definitions.Projectile(paths, id));
        }
        for (const auto& cast : data.ActionsOf<CastDesc>())
        {
            if (registry.actions.at(cast.id).catalogOnly)
            {
                if (!registry.offline)
                {
                    throw std::invalid_argument(cast.id + ": " + registry.actions.at(cast.id).description);
                }
                continue;
            }
            const auto& projectile = cast.effect == "ToyKit.Projectile" ? cast.projectile :
                                     registry.castEffects.at(cast.effect).projectile;
            if (!projectile.empty())
            {
                registry.castProjectiles.emplace(cast.id, definitions.Projectile(paths, projectile));
            }
        }
        StateGraph graph = definition;
        auto scripts = ResolveGraphScripts(resolver, graph);
        return {data, std::move(registry), std::move(graph), std::move(scripts)};
    }
    catch (const std::exception& e)
    {
        throw std::runtime_error(data.id + " " + path.string() + ": " + e.what());
    }
}

CharacterAsset CharacterTemplate::Instantiate() const
{
    return {data, registry, graph, Prepare(registry, graph, data.id, scripts, false)};
}

CharacterAsset ResolveCharacter(CharacterResolver resolver, const CharacterDesc& data, const StateGraph* draft)
{
    auto resolved = ResolveCharacterTemplate(std::move(resolver), data, draft);
    auto behaviors = Prepare(resolved.registry, resolved.graph, data.id, resolved.scripts, false);
    return {std::move(resolved.data), std::move(resolved.registry), std::move(resolved.graph), std::move(behaviors)};
}
}
