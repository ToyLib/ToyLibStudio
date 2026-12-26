#pragma once
#include "KitCharacter/CharacterRegistry.h"
#include "KitCore/DefinitionPaths.h"
#include <tuple>
#include <exception>

namespace toy::kit::runtime {

// One snapshot per scene. Refresh invalidates definitions for future spawns only.
// Never cache native handlers, actor bindings, Lua VMs or mutable editor drafts.
class CharacterDefinitions
{
public:
    CharacterDefinitions() = default;
    CharacterDefinitions(const DefinitionPaths& paths, std::shared_ptr<const ParticleCatalog> catalog);
    void Clear();
    std::shared_ptr<const LuaModules> Modules(const std::filesystem::path& local,
                                              const std::filesystem::path& utilities);
    const SkillProjectile& Projectile(const DefinitionPaths& paths, const std::string& id);
    const StateGraph& Graph(const std::filesystem::path& file,
                            const StateGraph* native = nullptr);

private:
    friend struct CharacterResolver;
    using Path = std::filesystem::path;
    // マウント変更後は同じ ID でも別の定義として扱う。
    using ProjectileKey = std::tuple<Path, Path, Path>;
    std::map<Path, std::shared_ptr<const ParticleCatalog>> particles;
    std::map<ProjectileKey, SkillProjectile> projectiles;
    std::map<ProjectileKey, std::exception_ptr> failedProjectiles;
    using Scripts = std::map<std::string, BehaviorDeclaration>;
    std::map<std::pair<std::filesystem::path, std::filesystem::path>, Scripts> scripts;
    std::shared_ptr<const std::string> LuaSource(const Path& file);
    std::map<std::pair<Path, Path>, std::shared_ptr<const LuaModules>> modules;
    std::map<Path, std::shared_ptr<const std::string>> luaSources;
    std::map<Path, std::exception_ptr> failedLuaSources;
    std::set<std::filesystem::path> verified;
    std::map<std::filesystem::path, StateGraph> graphs;
};

struct ResolvedBehaviorScript
{
    std::filesystem::path file;
    std::shared_ptr<const std::string> source;
    std::shared_ptr<const LuaModules> modules;
};

// 定義解決中だけ保持する。生成した個体にはパス設定やキャッシュを渡さない。
struct CharacterResolver
{
    CharacterRegistry registry;
    DefinitionPaths paths{{}, {}};
    CharacterResolver() = default;
    explicit CharacterResolver(DefinitionPaths mounted, std::shared_ptr<CharacterDefinitions> cache = {});
    CharacterDefinitions& Definitions() const { return *definitions; }

    ResolvedBehaviorScript ResolveScript(const CharacterRegistry::BehaviorSpec& spec) const;

    // 本編は作品がマウントした入力だけを使い、Generated は参照しない。
    static CharacterResolver ForRuntime(const DefinitionPaths& paths, const CharacterDesc& data,
                                         std::shared_ptr<CharacterDefinitions> definitions = {});
    // 制作時のみ Generated の照合と未リンク API の復元を行う。
    static CharacterResolver ForProject(const DefinitionPaths& paths, const CharacterDesc& data,
                                         std::shared_ptr<CharacterDefinitions> definitions = {});

private:
    void LoadScripts();
    std::shared_ptr<CharacterDefinitions> definitions = std::make_shared<CharacterDefinitions>();
};

void ValidateCharacterGraph(const CharacterRegistry& registry, const CharacterDesc& data, const StateGraph& graph);
std::filesystem::path ResolveScriptPath(const DefinitionPaths& paths,
                                        const CharacterRegistry::BehaviorSpec& spec);

} // namespace toy::kit::runtime
