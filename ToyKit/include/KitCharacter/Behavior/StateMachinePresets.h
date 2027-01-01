#pragma once
#include "KitCharacter/Module/CharacterModule.h"

namespace toy::kit {

// 実行中の状態は持たない。毎回原本を組み立て、ゲーム側の差分を適用する。
class StateMachinePreset
{
public:
    virtual ~StateMachinePreset() = default;
    runtime::StateGraph Build(const std::string& id)
    {
        graph = {};
        graph.id = id;
        Define();
        Configure();
        runtime::ValidateStructure(graph);
        return std::move(graph);
    }

protected:
    virtual void Define() = 0;
    virtual void Configure() {}
    void InitialState(std::string id) { graph.initial = std::move(id); }
    character::AgentSettings& Agent() { return graph.agent; }

    // 既存状態の差し替えでは、パラメーターと遷移順を保持する。
    StateGraphBuilder::Row State(std::string id)
    {
        for (std::size_t i = 0; i < graph.states.size(); ++i)
        {
            if (graph.states[i].id == id)
            {
                return {graph, i};
            }
        }
        return StateGraphBuilder(graph).State(std::move(id));
    }
    StateGraphBuilder::Transitions AnyState() { return StateGraphBuilder(graph).AnyState(); }
    StateGraphBuilder::Transitions From(std::string id) { return StateGraphBuilder(graph).From(std::move(id)); }

    void Defeat()
    {
        AnyState().On("ToyKit.Defeated", "Dead", runtime::Operation::Reset);
        State("Dead").Behavior("ToyKit.Inactive");
    }

    void DialogueAndDefeat()
    {
        AnyState().On("ToyKit.Defeated", "Dead", runtime::Operation::Reset)
                  .On("ToyKit.Dialogue", "Dialogue", runtime::Operation::Push);
        State("Dialogue").Behavior("ToyKit.Inactive").On("ToyKit.DialogueEnded", "", runtime::Operation::Pop);
        State("Dead").Behavior("ToyKit.Inactive");
    }

private:
    runtime::StateGraph graph;
};

// 動作を伴わない Main だけを持つ、振る舞いを必要としないキャラクター用の定義。
class EmptyStateMachine : public StateMachinePreset
{
    void Define() final
    {
        InitialState("Main");
        State("Main").Behavior("ToyKit.Inactive");
    }
};

// 自律移動を行わず、待機を基本状態にするキャラクター用の定義。
class IdleStateMachine : public StateMachinePreset
{
    void Define() final
    {
        InitialState("Idle");
        State("Idle").Behavior("ToyKit.Idle");
        DialogueAndDefeat();
    }
};

// ロックオンの有無で Field と Battle を切り替え、どちらでもプレイヤー入力を受け取る。
class PlayerStateMachine : public StateMachinePreset
{
public:
    // ゲームが独自の条件を登録している場合は ID を指定できる。
    PlayerStateMachine(std::string locked = "ToyKit.TargetLocked", std::string released = "ToyKit.TargetReleased")
        : locked(std::move(locked)), released(std::move(released)) {}

    // 技の途中でロックが変わっても、実行と攻撃モーションが終わるまで遷移を待つ。
    static bool TargetLocked(const runtime::Observation& o)
    {
        return o.body.IsTargetLocked() && !o.actionRunning && !o.body.IsAttacking();
    }
    static bool TargetReleased(const runtime::Observation& o)
    {
        return !o.body.IsTargetLocked() && !o.actionRunning && !o.body.IsAttacking();
    }

private:
    std::string locked, released;
    void Define() final
    {
        InitialState("Field");
        State("Field").Behavior("ToyKit.PlayerControl");
        State("Battle").Behavior("ToyKit.PlayerControl");
        DialogueAndDefeat();
        From("Field").On(locked, "Battle");
        From("Battle").On(released, "Field");
    }
};

// 戦闘センサーを持たない NPC は巡回と会話だけを使う。
class NpcPatrolStateMachine : public StateMachinePreset
{
    void Define() final
    {
        InitialState("Patrol");
        State("Patrol").Behavior("ToyKit.Preset.Patrol");
        DialogueAndDefeat();
    }
};

// 巡回を起点に警戒と近接戦闘へ移り、対象を失うと持ち場へ戻る。
class PatrolStateMachine : public StateMachinePreset
{
    void Define() final
    {
        InitialState("Patrol");
        State("Patrol").Behavior("ToyKit.Preset.Patrol");
        State("Alert").Behavior("ToyKit.Watch");
        State("Battle").Behavior("ToyKit.BasicMelee");
        State("Return").Lua("ToyKit.Preset.ReturnHome");
        Defeat();
        From("Patrol").On("ToyKit.Attacked", "Battle").On("ToyKit.TargetSeen", "Alert");
        From("Alert").On("ToyKit.TargetLost", "Return").On("ToyKit.Attacked", "Battle")
                     .On("ToyKit.AfterDelay", "Battle");
        From("Battle").On("ToyKit.TargetLost", "Return");
        From("Return").On("ToyKit.Attacked", "Battle").On("ToyKit.AtHome", "Patrol");
    }
};

// 待機中に対象を見つけると追跡し、近接戦闘と帰還を切り替える。
class EnemyStateMachine : public StateMachinePreset
{
    void Define() final
    {
        InitialState("Idle");
        State("Idle").Behavior("ToyKit.Idle");
        State("Chase").Behavior("ToyKit.Pursue");
        State("Battle").Behavior("ToyKit.BasicMelee");
        State("Return").Lua("ToyKit.Preset.ReturnHome");
        Defeat();
        From("Idle").On("ToyKit.Attacked", "Chase").On("ToyKit.TargetSeen", "Chase");
        From("Chase").On("ToyKit.TargetLost", "Return").On("ToyKit.InMeleeRange", "Battle");
        From("Battle").On("ToyKit.TargetLost", "Return");
        From("Return").On("ToyKit.Attacked", "Chase").On("ToyKit.AtHome", "Idle");
    }
};

// リーダーへの追従、交戦、再合流を切り替える仲間用の定義。
class CompanionStateMachine : public StateMachinePreset
{
    void Define() final
    {
        InitialState("Follow");
        State("Follow").Lua("ToyKit.Preset.FollowLeader");
        State("Battle").Behavior("ToyKit.BasicMelee");
        State("Return").Behavior("ToyKit.Regroup");
        Defeat();
        From("Follow").On("ToyKit.Regrouping", "Return").On("ToyKit.Attacked", "Battle")
                      .On("ToyKit.TargetSeen", "Battle");
        From("Battle").On("ToyKit.Regrouping", "Return").On("ToyKit.TargetLost", "Follow");
        From("Return").On("ToyKit.Regrouped", "Follow");
    }
};

// Designer は同じクラスから毎回独立した構成を生成する。CharacterRole::None は全員共通。
struct StateMachineOption
{
    const char* name;
    CharacterRole role;
    runtime::StateGraph (*build)(const std::string&);
    bool Supports(CharacterRole actor) const
    {
        return role == CharacterRole::None || role == actor;
    }
};

inline const auto& StateMachinePresets()
{
    static const StateMachineOption options[] = {
        {"Empty", CharacterRole::None, [](const std::string& id) { return EmptyStateMachine{}.Build(id); }},
        {"Idle", CharacterRole::None, [](const std::string& id) { return IdleStateMachine{}.Build(id); }},
        {"Patrol", CharacterRole::NPC, [](const std::string& id) { return NpcPatrolStateMachine{}.Build(id); }},
        {"Patrol", CharacterRole::Enemy, [](const std::string& id) { return PatrolStateMachine{}.Build(id); }},
        {"Player", CharacterRole::Player, [](const std::string& id) { return PlayerStateMachine{}.Build(id); }},
        {"Companion", CharacterRole::Companion, [](const std::string& id) { return CompanionStateMachine{}.Build(id); }},
        {"Enemy", CharacterRole::Enemy, [](const std::string& id) { return EnemyStateMachine{}.Build(id); }},
    };
    return options;
}

} // namespace toy::kit
