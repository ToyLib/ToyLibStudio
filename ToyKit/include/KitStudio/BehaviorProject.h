#pragma once
#include "KitCore/DefinitionPaths.h"

#include "KitCharacter/CharacterRegistry.h"

namespace toy::kit::runtime {

std::string ReadLuaSource(const std::filesystem::path& file);
std::string ReadScript(const DefinitionPaths& paths, const std::string& script);
void SaveScript(const DefinitionPaths& paths, const std::string& script,
                const std::string& source, const std::string* original);

struct BehaviorCatalog
{
    std::map<std::string, StateGraph> definitions;
    std::set<std::string> found;
    std::vector<std::string> issues;
};

struct BehaviorEdit
{
    BehaviorDeclaration declaration;
    struct Original
    {
        std::string source;
        std::vector<std::string> actions;
    };
    std::optional<Original> original;
};

// original がなければ新規作成。C++ 原本の場合だけ actor ごとの差分を保存する。
struct BehaviorSave
{
    const CharacterDesc& actor;
    const StateGraph& graph;
    const StateGraph* original = nullptr;
    const StateGraph* nativeBaseline = nullptr; // 差分を適用した編集開始時の状態
    std::filesystem::path characterDirectory;
    const CharacterDesc* originalCharacter = nullptr;
    std::vector<BehaviorEdit> edits;
};

class BehaviorProject
{
public:
    explicit BehaviorProject(DefinitionPaths root) : paths(std::move(root)) {}
    BehaviorCatalog Scan() const;
    bool NameAvailable(const std::string& name) const;
    bool CanEditDeclaration(const std::string& script) const;
    StateGraph Effective(const StateGraph& original, const std::string& actorId) const;
    void SaveGraph(const StateGraph& graph, const StateGraph* original) const;

    // Lua と宣言の公開後にプロジェクト固有の参照を検証し、最後にグラフとキャラクターを保存する。
    void Save(const BehaviorSave& save, const std::function<void()>& validate) const;

private:
    DefinitionPaths paths;
    std::filesystem::path Overrides(const std::string& actorId) const;
};

} // namespace toy::kit::runtime
