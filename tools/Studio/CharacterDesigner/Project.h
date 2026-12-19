#pragma once

#include "KitCharacter/CharacterFile.h"
#include "Common/Project.h"
#include "KitCharacter/CharacterRuntime.h"

#include <vector>
#include <map>

namespace character_designer {
using toy::kit::character::CharacterData;
using toy::kit::character::Collider;
using toy::kit::character::ValidId;

// 関数内で CharacterData を組み立てる C++ コード。保存対象の項目を出力する。
std::string CharacterCpp(const CharacterData& character, bool includeDefaults = false);

using studio::Project;
using studio::Utf8;
using studio::FindGames;

namespace rt = toy::kit::runtime;
struct BehaviorIndex
{
    std::map<std::string, rt::StateGraph> definitions;
    std::map<std::string, CharacterData> characters;
    std::map<std::string, std::vector<std::string>> users;
    std::vector<std::string> issues;
    void Refresh(const Project& project);
    void Validate(const Project& project, const CharacterData& c, const rt::StateGraph& d) const;
    void Save(const Project& project, const rt::StateGraph& d, bool overwrite);
};

// Pending scripts live only in the editor until the graph is committed.
struct BehaviorDraft
{
    using Spec = rt::CharacterRegistry::BehaviorSpec;
    std::map<std::string, Spec> scripts;
    std::map<std::string, std::string> originals;
    std::map<std::string, std::vector<std::string>> originalActions;
    void Apply(rt::CharacterRegistry& registry) const;
    std::string Add(const Project& project, const std::string& name, Spec spec, std::string source);
    std::string Copy(const Project& project, const std::string& name,
                     const rt::CharacterRegistry& registry, const std::string& id);
    std::string Name(const Project& project, std::string base) const;
    void Edit(const std::string& id, Spec spec, const std::string& original, const std::string& source);
    void Save(const Project& project, CharacterData& actor, rt::StateGraph graph,
              const std::string& baseline, const std::string& newGraph = {},
              const std::filesystem::path& characterDirectory = {}, bool overwriteCharacter = false) const;
};
std::string LuaTemplate();

struct CharacterEntry
{
    std::filesystem::path file;
    std::string label;
};

std::map<std::string, float> ScriptDefaults(const std::string& source);
std::string PlayerScriptTemplate();

enum class ScriptTemplate { Follow, LookAt, Empty };
std::string NPCScriptTemplate(ScriptTemplate type = ScriptTemplate::Follow);
std::vector<std::string> ListScripts(const std::filesystem::path& assets);
std::string ReadScript(const std::filesystem::path& assets, const std::string& script);
void CreateLuaBehavior(const Project& project, const std::string& name, const std::vector<std::string>& actions,
                       const toy::kit::character::BehaviorArgs& defaults = {});
void SaveScript(const std::filesystem::path& assets, const std::string& script,
                const std::string& source, const std::string* original);

std::vector<CharacterEntry> ListCharacters(const std::filesystem::path& directory);
std::string ModelPath(const std::filesystem::path& game, const std::filesystem::path& file);

// 大文字小文字を区別せず、"Armature|" のような接頭辞は省いて指定できる。無ければ -1。
int FindClip(const std::vector<std::string>& clips, const std::string& name);
}
