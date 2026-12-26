#pragma once
#include "KitCharacter/CharacterRegistry.h"

namespace toy::kit::runtime {

// Lua の実行環境は個体ごとに作る。編集中のソースがあれば保存済みのファイルより優先する。
struct PreparedBehavior
{
    std::vector<std::string> actions;
    std::unique_ptr<Behavior> instance;
};
using PreparedBehaviors = std::map<std::string, PreparedBehavior>;

struct CharacterAsset;

// シーン内で共有する定義。Lua VM と Behavior は生成のたびに作る。
struct CharacterTemplate
{
    struct Script { std::filesystem::path file; std::string source; };
    CharacterDesc data;
    CharacterRegistry registry;
    StateGraph graph;
    std::map<std::string, Script> scripts;

    CharacterAsset Instantiate() const;
};

CharacterTemplate ResolveCharacterTemplate(CharacterRegistry registry, const CharacterDesc& data,
                                           const StateGraph* draft = nullptr);

struct CharacterAsset
{
    CharacterDesc data;
    CharacterRegistry registry;
    StateGraph graph;
    PreparedBehaviors behaviors;
};

std::unique_ptr<Behavior> ResolveBehavior(const CharacterRegistry& registry,
                                          const character::StateDefinition& row, const std::string& actor);
PreparedBehaviors ResolveScripts(const CharacterRegistry& registry, const StateGraph& graph,
                                 const std::string& actor);
CharacterAsset ResolveCharacter(CharacterRegistry registry, const CharacterDesc& data,
                                const StateGraph* draft = nullptr);
}
