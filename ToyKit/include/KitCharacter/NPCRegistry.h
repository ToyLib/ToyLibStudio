#pragma once

#include "KitBehavior/AgentStates.h"
#include "KitCharacter/CharacterFactory.h"
#include <functional>
#include <map>
#include <stdexcept>

namespace toy::kit { class LuaBehavior; }
namespace toy::kit::character {

// ゲーム固有の技名を解釈する入力窓口。各状態の Lua は独立した self を持つ。
class CombatBehavior;
class PlayerLuaControls : public IBehavior
{
public:
    virtual void OnLuaInput(LuaBehavior& script, Character& body, const InputState& input) = 0;
};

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
class StateDefinitions
{
public:
    void Add(const std::string& id, Spec spec)
    {
        const auto dot = id.find('.');
        if (dot == id.npos || !ValidId(id.substr(0, dot)) || !ValidId(id.substr(dot + 1)) ||
            !spec.create || !mEntries.emplace(id, std::move(spec)).second)
            throw std::invalid_argument("Invalid or duplicate state registration: " + id);
    }
    const Spec& Get(const std::string& id) const
    {
        const auto it = mEntries.find(id);
        if (it == mEntries.end()) throw std::invalid_argument("Unregistered state definition: " + id);
        return it->second;
    }
    const auto& Entries() const { return mEntries; }
private:
    std::map<std::string, Spec> mEntries;
};

using BehaviorRegistry = StateDefinitions<BehaviorSpec>;
using ConditionRegistry = StateDefinitions<ConditionSpec>;

struct CharacterStateRegistry
{
    explicit CharacterStateRegistry(CharacterRole role = CharacterRole::NPC);
    CharacterRole role;
    using PlayerFactory = std::function<std::unique_ptr<IBehavior>(Application*, const PlayerControlDesc&)>;
    PlayerFactory playerFactory;
    BehaviorRegistry behaviors;
    ConditionRegistry conditions;

    // 起動時にプロジェクトのフォルダ名で登録。別プロジェクトへの切り替え時に混ぜない。
    static CharacterStateRegistry& ForGame(const std::string& game, CharacterRole role = CharacterRole::NPC);
    static const CharacterStateRegistry& ForAssets(std::filesystem::path assets, CharacterRole role = CharacterRole::NPC);
};

// 構造検査は未登録の ID を許容。実行・保存時は対象ゲームの定義とファイルも確認する。
void ValidateStateMachine(const CharacterData& c);
std::vector<std::string> ValidateCharacterStates(const CharacterData& c, const std::filesystem::path& assets,
                                            const CharacterStateRegistry& registry);
AgentStateBuilder BuildCharacterStates(const CharacterData& c, Prefab* target, const std::filesystem::path& assets,
                                 const CharacterStateRegistry& registry, bool preview = false,
                                 std::shared_ptr<IBehavior> controls = {},
                                 EnemyTargeting targeting = EnemyTargeting::Fixed);

// 戦闘用の標準構成と、敵・味方に共通の戦闘手順。
StateMachineData FighterMachine(CharacterRole role);
const CombatBehavior* ActiveCombat(const IBehavior* behavior);

// Phase 8.3 で公開した NPC 用の呼び出し。
using NPCRegistry = CharacterStateRegistry;
inline auto ValidateNPCStates(const CharacterData& c, const std::filesystem::path& assets, const NPCRegistry& registry)
{
    return ValidateCharacterStates(c, assets, registry);
}
inline auto BuildNPCStates(const CharacterData& c, Prefab* target, const std::filesystem::path& assets,
                           const NPCRegistry& registry, bool preview = false)
{
    return BuildCharacterStates(c, target, assets, registry, preview);
}

} // namespace toy::kit::character
