#pragma once

#include "KitCharacter/Behavior/BehaviorDraft.h"
#include "KitCharacter/Behavior/BehaviorIndex.h"

#include "KitCharacter/Definition/CharacterFile.h"
#include "KitCharacter/Behavior/BehaviorProject.h"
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

std::string MotionIssue(const CharacterDesc& data, std::size_t clipCount);

namespace rt = toy::kit::runtime;
using rt::BehaviorIndex;
using rt::BehaviorDraft;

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

using rt::ReadScript;
using rt::SaveScript;

std::vector<CharacterEntry> ListCharacters(const toy::kit::DefinitionPaths& paths);
std::string ModelPath(const toy::kit::DefinitionPaths& paths, const std::filesystem::path& file);

// 大文字小文字を区別せず、"Armature|" のような接頭辞は省いて指定できる。無ければ -1。
int FindClip(const std::vector<std::string>& clips, const std::string& name);
}
