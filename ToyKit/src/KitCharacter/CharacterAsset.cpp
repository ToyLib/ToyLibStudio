#include "KitCharacter/CharacterAsset.h"
#include "KitProjectile/ProjectileJson.h"
#include "KitCharacter/BehaviorJson.h"

namespace toy::kit::runtime {

std::unique_ptr<Behavior> ResolveBehavior(const CharacterRegistry& registry,
                                          const character::StateDefinition& row, const std::string& actor)
{
    const auto& spec = registry.behaviors.at(row.behavior);
    if (row.implementation != "Lua") return spec.create(registry.ResolveParameters(row));
    const auto file = registry.ScriptPath(spec);
    auto source = spec.draftSource ? *spec.draftSource : ReadLuaSource(file);
    auto lua = MakeLuaStateBehavior(file, actor + "/" + row.id, std::move(source),
                                    registry.definitionPaths.Resolve(DefinitionPaths::Standard));
    lua->CaptureConsole(registry.console);
    return lua;
}

namespace {
PreparedBehaviors Prepare(const CharacterRegistry& registry, const StateGraph& graph,
                          const std::string& actor, bool scriptsOnly)
{
    PreparedBehaviors result;
    for (const auto& row : graph.states)
    {
        if (scriptsOnly && row.implementation != "Lua") continue;
        auto behavior = ResolveBehavior(registry, row, actor);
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

PreparedBehaviors ResolveScripts(const CharacterRegistry& registry, const StateGraph& graph,
                                 const std::string& actor)
{
    return Prepare(registry, graph, actor, true);
}

CharacterAsset ResolveCharacter(CharacterRegistry registry, const CharacterDesc& data, const StateGraph* draft)
{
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
        auto& definitions = registry.definitions ? *registry.definitions : local;
        const auto& paths = registry.definitionPaths;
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
        registry.Validate(data, definition);
        if (auto reason = registry.UnlinkedDependency(definition); !reason.empty())
            throw std::invalid_argument(reason);
        if (data.role == CharacterRole::Player && registry.skillProjectiles)
            registry.skillProjectiles = ResolveSkills(paths, data);
        auto behaviors = Prepare(registry, definition, data.id, false);
        StateGraph graph = definition;
        return {data, std::move(registry), std::move(graph), std::move(behaviors)};
    }
    catch (const std::exception& e)
    {
        throw std::runtime_error(data.id + " " + path.string() + ": " + e.what());
    }
}
}
