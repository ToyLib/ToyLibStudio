#pragma once
#include "KitCharacter/CharacterModule.h"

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
            if (graph.states[i].id == id) return {graph, i};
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

class EmptyStateMachine : public StateMachinePreset
{
    void Define() final
    {
        InitialState("Main");
        State("Main").Behavior("ToyKit.Inactive");
    }
};

class IdleStateMachine : public StateMachinePreset
{
    void Define() final
    {
        InitialState("Idle");
        State("Idle").Behavior("ToyKit.Idle");
        DialogueAndDefeat();
    }
};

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

} // namespace toy::kit
