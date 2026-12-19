#pragma once

#include "KitBehavior/AgentStates.h"
#include "KitCharacter/CharacterFile.h"
#include <functional>
#include <map>
#include <stdexcept>

namespace toy::kit::character {

struct ArgumentSpec
{
    float min, max;
    bool required = true;
};

struct BehaviorSpec
{
    std::string description;
    std::map<std::string, ArgumentSpec> parameters;
    std::vector<std::string> motions;
    // 引数の参照は生成中のみ有効。状態と個体ごとに別のインスタンスを返す。
    std::function<std::unique_ptr<IBehavior>(const CharacterData&, const BehaviorStateData&,
                                             const std::filesystem::path&)> create;
};

struct ConditionSpec
{
    std::string description;
    std::map<std::string, ArgumentSpec> args;
    std::function<AgentStateBuilder::Condition(const BehaviorArgs&)> create;
    bool required = false; // 必須遷移はゲーム側で指定し、全状態共通の行だけに許可
};

template<class Spec>
class NPCDefinitions
{
public:
    void Add(const std::string& id, Spec spec)
    {
        const auto dot = id.find('.');
        if (dot == id.npos || !ValidId(id.substr(0, dot)) || !ValidId(id.substr(dot + 1)) ||
            !spec.create || !mEntries.emplace(id, std::move(spec)).second)
            throw std::invalid_argument("Invalid or duplicate NPC registration: " + id);
    }
    const Spec& Get(const std::string& id) const
    {
        const auto it = mEntries.find(id);
        if (it == mEntries.end()) throw std::invalid_argument("Unregistered NPC definition: " + id);
        return it->second;
    }
    const auto& Entries() const { return mEntries; }
private:
    std::map<std::string, Spec> mEntries;
};

using BehaviorRegistry = NPCDefinitions<BehaviorSpec>;
using ConditionRegistry = NPCDefinitions<ConditionSpec>;

struct NPCRegistry
{
    NPCRegistry();
    BehaviorRegistry behaviors;
    ConditionRegistry conditions;

    // 起動時にプロジェクトのフォルダ名で登録。別プロジェクトへの切り替え時に混ぜない。
    static NPCRegistry& ForGame(const std::string& game);
    static const NPCRegistry& ForAssets(std::filesystem::path assets);
};

// 構造検査は未登録の ID を許容。実行・保存時は対象ゲームの定義とファイルも確認する。
void ValidateStateMachine(const CharacterData& c);
std::vector<std::string> ValidateNPCStates(const CharacterData& c, const std::filesystem::path& assets,
                                            const NPCRegistry& registry);
AgentStateBuilder BuildNPCStates(const CharacterData& c, Prefab* target, const std::filesystem::path& assets,
                                 const NPCRegistry& registry, bool preview = false);

} // namespace toy::kit::character
