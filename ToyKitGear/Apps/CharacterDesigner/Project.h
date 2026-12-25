#pragma once

#include "KitCharacter/CharacterFile.h"
#include "Common/Project.h"
#include "KitCharacter/CharacterRuntime.h"

#include <vector>
#include <map>

namespace character_designer {
using toy::kit::CharacterDesc;
using toy::kit::CharacterRole;
using toy::kit::Collider;
using toy::kit::character::ValidId;

using studio::Project;
using studio::Utf8;
using studio::FindGames;

std::string MotionIssue(const CharacterDesc& data, std::size_t clipCount);

namespace rt = toy::kit::runtime;
struct BehaviorIndex
{
    toy::kit::CharacterStatusRules status;
    std::map<std::string, rt::StateGraph> definitions;
    std::set<std::string> nativeOnly;
    std::map<std::string, std::string> assignments;
    std::map<std::string, rt::StateGraph> personal;
    const std::string& Id(const CharacterDesc& c) const
    {
        const auto it = assignments.find(c.id);
        return it == assignments.end() ? c.stateGraph : it->second;
    }
    const rt::StateGraph& Effective(const CharacterDesc& c) const
    {
        const auto it = personal.find(c.id);
        if (it != personal.end() && it->second.id == Id(c))
        {
            return it->second;
        }
        return definitions.at(Id(c));
    }
    std::map<std::string, CharacterDesc> characters;
    std::map<std::string, std::vector<std::string>> users;
    std::vector<std::string> issues;
    void Refresh(const Project& project);
    void Validate(const Project& project, const CharacterDesc& c, const rt::StateGraph& d) const;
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
    void Save(const Project& project, CharacterDesc& actor, rt::StateGraph graph,
              const std::string& baseline, const std::string& newGraph = {},
              const std::filesystem::path& characterDirectory = {}, const CharacterDesc* originalCharacter = nullptr,
              std::optional<bool> expectedNative = {}) const;
};

struct LuaTemplate
{
    std::string name, description;
    struct Parameter
    {
        std::string key;
        float value;
        rt::CharacterRegistry::Field field;
    };
    std::vector<Parameter> parameters;
};
const std::vector<LuaTemplate>& LuaTemplates();
BehaviorDraft::Spec LoadLuaTemplate(const Project& project, std::size_t index);

struct CharacterEntry
{
    std::filesystem::path file;
    std::string label;
};

std::string ReadScript(const std::filesystem::path& gameRoot, const std::string& script);
void SaveScript(const std::filesystem::path& gameRoot, const std::string& script,
                const std::string& source, const std::string* original);

std::vector<CharacterEntry> ListCharacters(const std::filesystem::path& directory);
std::string ModelPath(const std::filesystem::path& game, const std::filesystem::path& file);

// 大文字小文字を区別せず、"Armature|" のような接頭辞は省いて指定できる。無ければ -1。
int FindClip(const std::vector<std::string>& clips, const std::string& name);
}
