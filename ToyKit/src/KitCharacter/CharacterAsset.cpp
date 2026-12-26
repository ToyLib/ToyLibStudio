#include "KitCharacter/CharacterFile.h"
#include "KitCharacter/CharacterAsset.h"
#include "KitProjectile/ProjectileJson.h"
#include "KitCharacter/BehaviorJson.h"

namespace toy::kit::runtime {

namespace {
CharacterTemplate::Script ReadScript(const CharacterResolver& resolver, const CharacterRegistry::BehaviorSpec& spec)
{
    auto file = ResolveScriptPath(resolver.paths, spec);
    return {file, spec.draftSource ? *spec.draftSource : ReadLuaSource(file),
            resolver.paths.Resolve(DefinitionPaths::StandardAsset("Scripts/Utilities"))};
}

using Scripts = std::map<std::string, CharacterTemplate::Script>;

Scripts ReadScripts(const CharacterResolver& resolver, const StateGraph& graph)
{
    Scripts scripts;
    for (const auto& row : graph.states)
    {
        if (row.implementation == "Lua" && !scripts.contains(row.behavior))
            scripts.emplace(row.behavior, ReadScript(resolver, resolver.registry.behaviors.at(row.behavior)));
    }
    return scripts;
}

std::unique_ptr<Behavior> CreateBehavior(const CharacterRegistry& registry,
    const character::StateDefinition& row, const std::string& actor, const Scripts& scripts)
{
    const auto& spec = registry.behaviors.at(row.behavior);
    if (row.implementation != "Lua") return spec.create(registry.ResolveParameters(row));
    const auto& script = scripts.at(row.behavior);
    auto lua = MakeLuaStateBehavior(script.file, actor + "/" + row.id, script.source,
                                    script.utilityDirectory);
    lua->CaptureConsole(registry.console);
    return lua;
}

PreparedBehaviors Prepare(const CharacterRegistry& registry, const StateGraph& graph,
                          const std::string& actor, const Scripts& scripts, bool scriptsOnly)
{
    PreparedBehaviors result;
    for (const auto& row : graph.states)
    {
        if (scriptsOnly && row.implementation != "Lua") continue;
        auto behavior = CreateBehavior(registry, row, actor, scripts);
        if (!behavior) throw std::runtime_error("Cannot create " + row.behavior);
        if (auto error = behavior->PrepareEnter(); !error.empty())
            throw std::runtime_error(row.id + ": " + error);
        result.emplace(row.id, PreparedBehavior{registry.behaviors.at(row.behavior).requiredActions,
                                                 std::move(behavior)});
    }
    return result;
}

SkillProjectiles ResolveSkills(const DefinitionPaths& paths, const CharacterDesc& data)
{
    SkillProjectiles result;
    for (const auto& action : data.actions)
    {
        if (action.type == SkillType::Melee || result.contains(action.projectile)) continue;
        auto asset = LoadProjectile(paths, paths.Resolve(DefinitionPaths::Projectile(action.projectile)));
        auto particles = LoadProjectileParticles(paths, asset.desc);
        result.emplace(action.projectile, SkillProjectile{std::move(asset), std::move(particles)});
    }
    return result;
}
}

std::unique_ptr<Behavior> ResolveBehavior(const CharacterResolver& resolver,
                                          const character::StateDefinition& row, const std::string& actor)
{
    Scripts scripts;
    if (row.implementation == "Lua")
        scripts.emplace(row.behavior, ReadScript(resolver, resolver.registry.behaviors.at(row.behavior)));
    return CreateBehavior(resolver.registry, row, actor, scripts);
}

PreparedBehaviors ResolveScripts(const CharacterResolver& resolver, const StateGraph& graph,
                                 const std::string& actor)
{
    return Prepare(resolver.registry, graph, actor, ReadScripts(resolver, graph), true);
}

CharacterTemplate ResolveCharacterTemplate(CharacterResolver resolver, const CharacterDesc& data, const StateGraph* draft)
{
    if (data.role == CharacterRole::None) throw std::invalid_argument("Character runtime requires a role");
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
        CharacterDefinitions local;
        auto& definitions = resolver.definitions ? *resolver.definitions : local;
        const auto& paths = resolver.paths;
        const auto* selected = draft;
        if (!selected && paths.Enabled())
        {
            path = paths.Resolve(native ? DefinitionPaths::Override(data.id)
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
            throw std::invalid_argument(reason);
        if (data.role == CharacterRole::Player && registry.skillProjectiles)
            registry.skillProjectiles = ResolveSkills(paths, data);
        StateGraph graph = definition;
        auto scripts = ReadScripts(resolver, graph);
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
