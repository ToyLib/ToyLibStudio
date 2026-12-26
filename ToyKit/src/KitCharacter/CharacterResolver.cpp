#include "KitCharacter/StateGraphJson.h"
#include "KitCharacter/BehaviorJson.h"
#include "KitProjectile/ProjectileJson.h"
#include "KitParticle/ParticleJson.h"
#include "KitCharacter/CharacterResolver.h"
#include "BehaviorCatalog.h"
#include "CharacterValidation.h"
#include "../CharacterProfile.h"

namespace toy::kit::runtime {

CharacterResolver::CharacterResolver(DefinitionPaths mounted, std::shared_ptr<CharacterDefinitions> cache)
    : paths(std::move(mounted)), definitions(cache ? std::move(cache) : std::make_shared<CharacterDefinitions>())
{
}

CharacterResolver CharacterResolver::ForRuntime(const DefinitionPaths& paths, const CharacterDesc& data,
                                                  std::shared_ptr<CharacterDefinitions> definitions)
{
    CharacterResolver resolver(paths, std::move(definitions));
    resolver.registry.RegisterProject(resolver.paths.GameRoot().filename().string(), data);
    resolver.LoadScripts();
    return resolver;
}

CharacterResolver CharacterResolver::ForProject(const DefinitionPaths& paths, const CharacterDesc& data,
                                                  std::shared_ptr<CharacterDefinitions> definitions)
{
    CharacterResolver resolver(paths, std::move(definitions));
    auto& registry = resolver.registry;
    const bool linked = registry.RegisterProject(paths.GameRoot().filename().string(), data);
    const auto file = paths.DataRoot().empty() ? std::filesystem::path{}
        : std::filesystem::absolute(paths.Resolve(DefinitionPaths::CharacterAPI()));
    const bool verified = linked && resolver.definitions->verified.contains(file);
    if (!verified && std::filesystem::exists(file))
    {
        TOY_PROFILE_SCOPE(catalog);
        try
        {
            const bool matches = ReadBehaviorCatalog(registry, paths, file, linked);
            if (!linked)
                registry.catalogStatus = "生成済み API を参照中。ゲーム固有の C++ 実装は未リンクです。";
            else if (!matches)
                registry.catalogStatus = "API 一覧が古いためリンク済みの登録を使用します";
            else
                resolver.definitions->verified.insert(file);
        }
        catch (const std::exception& e)
        {
            registry.catalogStatus = e.what();
        }
    }
    else if (!linked)
    {
        registry.catalogStatus = "Kit 標準のみ。ゲーム API 未検証";
    }
    resolver.LoadScripts();
    return resolver;
}

std::filesystem::path ResolveScriptPath(const DefinitionPaths& paths,
                                        const CharacterRegistry::BehaviorSpec& spec)
{
    if (spec.preset)
    {
        return paths.Resolve(DefinitionPaths::StandardBehaviors() / spec.script);
    }
    return paths.BehaviorScript(spec.script);
}

void CharacterResolver::LoadScripts()
{
    auto& cache = definitions->scripts;
    const auto absolute = [](const std::filesystem::path& dir) {
        return dir.empty() ? dir : std::filesystem::absolute(dir);
    };
    const auto key = std::pair{absolute(paths.Resolve(DefinitionPaths::StandardBehaviors())),
                               absolute(paths.Directory(DefinitionPaths::BehaviorScripts))};
    auto found = cache.find(key);
    if (found == cache.end())
    {
        found = cache.emplace(key, ReadBehaviorDeclarations(paths)).first;
    }
    for (const auto& [id, declaration] : found->second)
    {
        if (!declaration.inherits)
        {
            if (!registry.behaviors.emplace(id, declaration.spec).second)
            {
                throw std::invalid_argument("Duplicate behavior spec " + id);
            }
            continue;
        }
        auto it = registry.behaviors.find(id);
        if (it == registry.behaviors.end())
        {
            if (!registry.catalogStatus.empty() && !registry.offline)
            {
                continue;
            }
            throw std::invalid_argument("Missing Behavior spec " + id);
        }
        if (it->second.preset || !it->second.script.empty())
        {
            throw std::invalid_argument("Duplicate behavior spec " + id);
        }
        it->second.script = declaration.spec.script;
    }
}

namespace {
std::filesystem::path Absolute(const std::filesystem::path& path)
{
    return path.empty() ? path : std::filesystem::absolute(path);
}
}

ResolvedBehaviorScript CharacterResolver::ResolveScript(const CharacterRegistry::BehaviorSpec& spec) const
{
    const auto file = ResolveScriptPath(paths, spec);
    const auto utilities = paths.Resolve(DefinitionPaths::StandardUtilities());
    // 下書きは空文字列も含めて優先し、保存済みのソースと混ぜない。
    if (spec.draftSource)
        return {file, std::make_shared<const std::string>(*spec.draftSource), utilities};

    const auto key = Absolute(file).lexically_normal();
    auto& sources = definitions->luaSources;
    auto& failures = definitions->failedLuaSources;
    if (auto it = sources.find(key); it != sources.end()) return {file, it->second, utilities};
    if (auto it = failures.find(key); it != failures.end()) std::rethrow_exception(it->second);
    try
    {
        auto source = std::make_shared<const std::string>(ReadLuaSource(file));
        sources.emplace(key, source);
        return {file, std::move(source), utilities};
    }
    catch (...)
    {
        failures.emplace(key, std::current_exception());
        throw;
    }
}

CharacterDefinitions::CharacterDefinitions(const DefinitionPaths& paths, std::shared_ptr<const ParticleCatalog> catalog)
{
    if (!catalog) throw std::invalid_argument("Missing particle catalog");
    particles.emplace(Absolute(paths.Directory(DefinitionPaths::Particles)), std::move(catalog));
}

void CharacterDefinitions::Clear()
{
    scripts.clear();
    luaSources.clear();
    failedLuaSources.clear();
    verified.clear();
    graphs.clear();
    particles.clear();
    projectiles.clear();
    failedProjectiles.clear();
}

const SkillProjectile& CharacterDefinitions::Projectile(const DefinitionPaths& paths, const std::string& id)
{
    if (!paths.Enabled() || !DefinitionPaths::ValidId(id))
        throw std::invalid_argument("Invalid projectile reference: " + id);
    const auto file = Absolute(paths.Resolve(DefinitionPaths::Projectile(id)));
    const auto directory = Absolute(paths.Directory(DefinitionPaths::Particles));
    const ProjectileKey key{file, directory, Absolute(paths.Directory(DefinitionPaths::ProjectileScripts))};
    if (auto it = projectiles.find(key); it != projectiles.end()) return it->second;
    if (auto it = failedProjectiles.find(key); it != failedProjectiles.end()) std::rethrow_exception(it->second);
    try
    {
        auto asset = LoadProjectile(paths, file);
        auto& catalog = particles[directory];
        if (!catalog) catalog = std::make_shared<ParticleCatalog>(ReadParticleCatalog(paths));
        auto effects = ResolveProjectileParticles(*catalog, asset.desc);
        return projectiles.emplace(key, SkillProjectile{std::move(asset), std::move(effects)}).first->second;
    }
    catch (...)
    {
        failedProjectiles.emplace(key, std::current_exception());
        throw;
    }
}

const StateGraph& CharacterDefinitions::Graph(const std::filesystem::path& file,
                                              const StateGraph* native)
{
    const auto key = std::filesystem::absolute(file);
    if (auto it = graphs.find(key); it != graphs.end())
    {
        return it->second;
    }
    return graphs.emplace(key, native ? ApplyOverrides(*native, file) : ReadDefinition(file)).first->second;
}

// 状態グラフから参照する振る舞い、条件、アクションが登録内容と整合するかを検証する。
void ValidateCharacterGraph(const CharacterRegistry& registry, const CharacterDesc& data, const StateGraph& d)
{
    ValidateStructure(d);
    toy::kit::detail::ValidateCharacterBody(data);
    if (const auto expected = registry.GraphId(data); d.id != expected)
    {
        throw std::invalid_argument("Expected behavior " + expected);
    }
    for (const auto& row : d.states)
    {
        if (!registry.behaviors.contains(row.behavior))
        {
            throw std::invalid_argument(row.id + ": unknown behavior " + row.behavior);
        }
        const auto& spec = registry.behaviors.at(row.behavior);
        if ((row.implementation == "Lua" && spec.script.empty()) ||
            (row.implementation == "C++" && !spec.create && !spec.catalogOnly) ||
            (row.implementation != "Lua" && row.implementation != "C++"))
        {
            throw std::invalid_argument(row.id + ": missing implementation " + row.implementation);
        }
        const auto& schema = registry.StateParameters(row);
        if ((schema.parameterSchema == "ToyKit.Preset.FollowLeader" || spec.parameterSchema == "ToyKit.Preset.FollowLeader")
            && data.role != CharacterRole::Companion)
        {
            throw std::invalid_argument(row.id + "：FollowLeader は Companion 専用です。");
        }
        auto stateValues = row.parameters;
        if (registry.StandardSchemas().contains(row.parameterSchema))
        {
            std::erase_if(stateValues, [&](const auto& item) {
                return !schema.defaults.contains(item.first) && spec.defaults.contains(item.first);
            });
        }
        if (auto issue = schema.ParameterIssue(stateValues))
        {
            throw std::invalid_argument(row.id + "：" + issue->message);
        }
        if (&schema != &spec)
        {
            auto shared = schema.Resolve(row.parameters);
            std::erase_if(shared, [&](const auto& pair) { return !spec.defaults.contains(pair.first); });
            if (auto issue = spec.ParameterIssue(shared))
            {
                throw std::invalid_argument(row.id + "：" + issue->message);
            }
        }
        for (const auto& action : spec.requiredActions)
        {
            const auto it = registry.actions.find(action);
            if (it == registry.actions.end())
            {
                throw std::invalid_argument(row.id + ": missing action " + action);
            }
            if (it->second.playerOnly && data.role != CharacterRole::Player)
            {
                throw std::invalid_argument(row.id + ": player-only action " + action);
            }
        }
    }
    if (data.role == CharacterRole::Companion)
    {
        registry.CompanionDistances(d);
    }
    for (const auto& r : d.transitions)
    {
        if (r.IsEvent())
        {
            if (!EventDesc::ValidName(r.name))
            {
                throw std::invalid_argument(r.from + ": invalid Behavior event " + r.name);
            }
        }
        else if (!registry.conditions.contains(r.name))
        {
            throw std::invalid_argument(r.from + ": unknown condition " + r.name);
        }
    }
}

} // namespace toy::kit::runtime
