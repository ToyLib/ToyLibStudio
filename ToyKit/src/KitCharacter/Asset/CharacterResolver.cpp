#include "KitCharacter/Behavior/StateGraphJson.h"
#include "KitCharacter/Behavior/BehaviorJson.h"
#include "KitCharacter/Behavior/LuaActions.h"
#include "KitScript/LuaEngine.h"
#include "KitProjectile/ProjectileResolver.h"
#include "KitParticle/ParticleJson.h"
#include "KitCharacter/Asset/CharacterResolver.h"
#include "../Behavior/BehaviorCatalog.h"
#include "../Definition/CharacterValidation.h"
#include "../../CharacterProfile.h"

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
    // 未リンクの作品では API 読み込み後に初めて作品提供のプリセットが揃う。
    const bool hasReferences = data.FindAction<PresetActionDesc>() != nullptr;
    CharacterDesc providers;
    if (hasReferences)
    {
        providers = data;
        providers.RemoveActions<PresetActionDesc>();
    }
    const bool linked = registry.RegisterProject(paths.GameRoot().filename().string(), hasReferences ? providers : data);
    const auto file = paths.DataRoot().empty() ? std::filesystem::path{}
        : std::filesystem::absolute(paths.Source(DefinitionPaths::CharacterAPI()));
    const bool verified = linked && resolver.definitions->verified.contains(file);
    if (!verified)
    {
        TOY_PROFILE_SCOPE(catalog);
        try
        {
            switch (ReadBehaviorCatalog(registry, paths, file, linked))
            {
            case CatalogResult::Missing:
                if (!linked)
                {
                    registry.catalogStatus = "Kit 標準のみ。ゲーム API 未検証";
                }
                break;
            case CatalogResult::Imported:
                registry.catalogStatus = "生成済み API を参照中。ゲーム固有の C++ 実装は未リンクです。";
                break;
            case CatalogResult::Stale:
                registry.catalogStatus = "API 一覧が古いためリンク済みの登録を使用します";
                break;
            case CatalogResult::Verified:
                resolver.definitions->verified.insert(file);
                break;
            }
        }
        catch (const std::exception& e)
        {
            registry.catalogStatus = e.what();
        }
    }
    for (const auto& ref : data.ActionsOf<PresetActionDesc>())
    {
        registry.RegisterBinding(ref.id, ref.preset);
    }
    resolver.LoadScripts();
    return resolver;
}

std::filesystem::path ResolveScriptPath(const DefinitionPaths& paths,
                                        const CharacterRegistry::BehaviorSpec& spec)
{
    if (spec.preset)
    {
        return paths.Source(DefinitionPaths::StandardBehaviors() / spec.script);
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
            registry.RegisterDefinition(id, declaration.spec);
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
    auto source = spec.draftSource ? std::make_shared<const std::string>(*spec.draftSource)
                                   : definitions->sources.Read(file);
    if (source->find("requestSlot") != std::string::npos)
    {
        const auto usage = ScanActions(*source);
        for (const auto& slot : usage.slots)
        {
            if (!spec.actionSlots.contains(slot))
            {
                throw std::invalid_argument(spec.script + ": unknown Action slot " + slot);
            }
        }
        if (!usage.dynamicSlotLines.empty())
        {
            throw std::invalid_argument(spec.script + ": use a literal slot name in requestSlot");
        }
    }
    return {file, std::move(source), definitions->Modules(file.parent_path(), paths.Resolve(DefinitionPaths::StandardUtilities()))};
}

std::shared_ptr<const LuaModules> CharacterDefinitions::Modules(const Path& local, const Path& utilities)
{
    namespace fs = std::filesystem;
    const auto key = std::pair{Absolute(local).lexically_normal(), Absolute(utilities).lexically_normal()};
    if (auto it = modules.find(key); it != modules.end())
    {
        return it->second;
    }
    auto result = std::make_shared<LuaModules>();
    // 動的な名前や入れ子の require にも対応するため、許可された直下の候補を一括取得する。
    auto collect = [&](const Path& dir, std::string_view prefix) {
        std::error_code ec;
        if (dir.empty() || !fs::is_directory(fs::symlink_status(dir, ec)))
        {
            return;
        }
        if (!prefix.empty() && !fs::is_directory(fs::symlink_status(dir.parent_path(), ec)))
        {
            return;
        }
        for (const auto& entry : fs::directory_iterator(dir))
        {
            const auto& file = entry.path();
            if (file.extension() != ".lua" || !fs::is_regular_file(entry.symlink_status(ec)))
            {
                continue;
            }
            const auto name = file.stem().string();
            if (!LuaModules::ValidName(name))
            {
                continue;
            }
            try
            {
                result->sources.emplace(std::string(prefix) + name,
                    LuaModules::Module{"@" + file.generic_string(), sources.Read(file)});
            }
            catch (const std::runtime_error&)
            {
                // 無関係なファイルの破損では停止しない。要求された場合だけ VM がエラーを返す。
            }
        }
    };
    collect(key.first, {});
    collect(key.second, LuaModules::UtilitiesPrefix);
    modules.emplace(key, result);
    return result;
}

CharacterDefinitions::CharacterDefinitions(const DefinitionPaths& paths, std::shared_ptr<const ParticleCatalog> catalog)
{
    if (!catalog)
    {
        throw std::invalid_argument("Missing particle catalog");
    }
    particles.emplace(Absolute(paths.Directory(DefinitionPaths::Particles)), std::move(catalog));
}

void CharacterDefinitions::Clear()
{
    scripts.clear();
    modules.clear();
    sources.Clear();
    verified.clear();
    graphs.clear();
    particles.clear();
    projectiles.clear();
    failedProjectiles.clear();
}

const SkillProjectile& CharacterDefinitions::Projectile(const DefinitionPaths& paths, const std::string& id)
{
    if (!paths.Enabled() || !DefinitionPaths::ValidId(id))
    {
        throw std::invalid_argument("Invalid projectile reference: " + id);
    }
    const auto file = paths.Resolve(DefinitionPaths::Projectile(id));
    const auto directory = Absolute(paths.Directory(DefinitionPaths::Particles));
    const ProjectileKey key{Absolute(file), directory, Absolute(paths.Directory(DefinitionPaths::ProjectileScripts))};
    if (auto it = projectiles.find(key); it != projectiles.end())
    {
        return it->second;
    }
    if (auto it = failedProjectiles.find(key); it != failedProjectiles.end())
    {
        std::rethrow_exception(it->second);
    }
    try
    {
        auto asset = ResolveProjectile(paths, file, sources);
        auto& catalog = particles[directory];
        if (!catalog)
        {
            catalog = std::make_shared<ParticleCatalog>(ReadParticleCatalog(paths));
        }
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
        if ((schema.parameterSchema == "ToyKit.Preset.FollowLeader" || spec.parameterSchema == "ToyKit.Preset.FollowLeader" ||
             schema.parameterSchema == "ToyKit.Preset.AerialFollow" || spec.parameterSchema == "ToyKit.Preset.AerialFollow")
            && data.role != CharacterRole::Companion)
        {
            throw std::invalid_argument(row.id + "：リーダー追従は Companion 専用です。");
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
        const auto resolved = spec.ResolveActions(row.actionBindings);
        for (const auto& [name, id] : resolved.slots)
        {
            const auto it = registry.actions.find(id);
            if (it != registry.actions.end() && it->second.preset != spec.actionSlots.at(name).preset)
            {
                throw std::invalid_argument(row.id + ": incompatible Action " + id + " for slot " + name);
            }
        }
        for (const auto& action : resolved.ids)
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
