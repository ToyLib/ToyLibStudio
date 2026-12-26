#pragma once
#include "KitCharacter/CharacterRegistry.h"
#include "KitCore/DefinitionPaths.h"

namespace toy::kit::runtime {

// One snapshot per scene. Refresh invalidates definitions for future spawns only.
// Never cache native handlers, actor bindings, Lua VMs or mutable editor drafts.
class CharacterDefinitions
{
public:
    void Clear() { scripts.clear(); verified.clear(); graphs.clear(); }
    const StateGraph& Graph(const std::filesystem::path& file,
                            const StateGraph* native = nullptr);

private:
    friend struct CharacterResolver;
    using Scripts = std::map<std::string, BehaviorDeclaration>;
    std::map<std::pair<std::filesystem::path, std::filesystem::path>, Scripts> scripts;
    std::set<std::filesystem::path> verified;
    std::map<std::filesystem::path, StateGraph> graphs;
};

// 定義解決中だけ保持する。生成した個体にはパス設定やキャッシュを渡さない。
struct CharacterResolver
{
    CharacterRegistry registry;
    DefinitionPaths paths{{}, {}};
    std::shared_ptr<CharacterDefinitions> definitions{};

    // 本編は作品がマウントした入力だけを使い、Generated は参照しない。
    static CharacterResolver ForRuntime(const AssetManager& assets, const CharacterDesc& data,
                                         std::shared_ptr<CharacterDefinitions> definitions = {});
    // 制作時のみ Generated の照合と未リンク API の復元を行う。
    static CharacterResolver ForProject(const DefinitionPaths& paths, const CharacterDesc& data,
                                         std::shared_ptr<CharacterDefinitions> definitions = {});

private:
    void LoadScripts();
};

void ValidateCharacterGraph(const CharacterRegistry& registry, const CharacterDesc& data, const StateGraph& graph);
std::filesystem::path ResolveScriptPath(const DefinitionPaths& paths,
                                        const CharacterRegistry::BehaviorSpec& spec);

} // namespace toy::kit::runtime
