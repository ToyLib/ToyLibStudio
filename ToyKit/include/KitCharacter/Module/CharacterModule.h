#pragma once
#include "KitCharacter/Definition/CharacterFile.h"
#include "KitCharacter/Module/ResidentActions.h"

#include <algorithm>
#include <cmath>
#include <type_traits>

namespace toy::kit {

// 登録時はデフォルト構築して定義だけを読む。実行個体やシーンは不要。
class ActionDefinition
{
public:
    virtual ~ActionDefinition() = default;
    virtual std::string Id() const = 0;
    virtual std::string Description() const = 0;
    virtual bool PlayerOnly() const { return false; }
    virtual bool RequiresInput() const { return false; }
    virtual bool AllowWhileBusy() const { return false; }
    virtual bool AllowDuringHitStop() const { return false; }

    virtual runtime::ActionSpec Definition() const
    {
        runtime::ActionSpec spec;
        spec.id = Id();
        spec.description = Description();
        spec.playerOnly = PlayerOnly();
        spec.requiresInput = RequiresInput();
        spec.allowWhileBusy = AllowWhileBusy();
        spec.allowDuringHitStop = AllowDuringHitStop();
        return spec;
    }
};

// 個体の共有データを必要とする技。実行インスタンスの生成時だけ Bind する。
template<class State>
class ResidentAction : public ActionDefinition
{
public:
    using SharedState = State;
    virtual void Bind(State&) = 0;
};

// 要求を受けた時点で処理が完結し、後続フレームでの更新を必要としないアクション。
class InstantAction : public ActionDefinition
{
public:
    virtual bool Execute(Character&, const runtime::ActionRequest&) = 0;
};

// 処理を委譲するゲーム側のサービス名と、要求に使うアクション ID を対応付ける。
class ServiceAction : public ActionDefinition
{
public:
    virtual std::string Service() const = 0;
};

// 要求ごとに生成される継続動作。Body は Start 以降だけ有効。
class Action : public ActionDefinition, public runtime::ActionInstance
{
protected:
    Character& Body() const { return *body; }
    virtual void Start() {}
    virtual void Update(float dt) = 0;
    void Finish() { completed = true; }

private:
    Character* body{};
    bool completed{};

    void Start(Character& actor, const runtime::ActionRequest&) final
    {
        body = &actor;
        Start();
    }
    runtime::ActionStatus Update(Character&, float dt) final
    {
        if (!completed)
        {
            Update(dt);
        }
        return completed ? runtime::ActionStatus::Completed : runtime::ActionStatus::Running;
    }
};

// モジュールが公開する振る舞いに、識別子と必要なアクション、引数の既定値を定義する。
class Behavior : public runtime::Behavior
{
public:
    virtual std::string Id() const = 0;
    virtual std::vector<std::string> RequiredActions() const = 0;
    virtual character::BehaviorArgs Defaults() const { return {}; }
};


// グラフは Registry が所有する。遷移の優先順位は On を呼んだ順。
class StateGraphBuilder
{
    runtime::StateGraph& graph;
public:
    explicit StateGraphBuilder(runtime::StateGraph& graph) : graph(graph) {}

    // 遷移元を固定し、同じ状態から出る複数の遷移条件をグラフに追加する。
    class Transitions
    {
        runtime::StateGraph& graph;
        std::string from;
    public:
        Transitions(runtime::StateGraph& graph, std::string from) : graph(graph), from(std::move(from)) {}
        Transitions& OnEvent(std::string name, std::string to,
                             runtime::Operation operation = runtime::Operation::Change)
        {
            if (!EventDesc::ValidName(name))
            {
                throw std::invalid_argument("Invalid Behavior event");
            }
            graph.transitions.push_back({from, std::move(to), std::move(name), operation, runtime::TransitionTrigger::Event});
            return *this;
        }
        Transitions& On(std::string condition, std::string to,
                        runtime::Operation operation = runtime::Operation::Change)
        {
            graph.transitions.push_back({from, std::move(to), std::move(condition), operation});
            return *this;
        }
    };

    // 一つの状態に振る舞いを割り当て、その状態からの遷移も続けて定義する。
    class Row : public Transitions
    {
        runtime::StateGraph& graph;
        std::size_t index;
    public:
        Row(runtime::StateGraph& graph, std::size_t index)
            : Transitions(graph, graph.states.at(index).id), graph(graph), index(index) {}

        Row& Behavior(std::string id)
        {
            graph.states[index].behavior = std::move(id);
            graph.states[index].implementation = "C++";
            return *this;
        }

        template<class T>
        Row& Behavior()
        {
            const T instance;
            return Behavior(static_cast<const toy::kit::Behavior&>(instance).Id());
        }

        Row& Lua(std::string id)
        {
            graph.states[index].behavior = std::move(id);
            graph.states[index].implementation = "Lua";
            return *this;
        }

        Row& BindSignal(std::string slot, std::string event)
        {
            graph.states[index].signalBindings[std::move(slot)] = std::move(event);
            return *this;
        }

        Row& BindAction(std::string slot, std::string action)
        {
            graph.states[index].actionBindings[std::move(slot)] = std::move(action);
            return *this;
        }

        Row& Parameters(character::BehaviorArgs values, std::string schema = {})
        {
            graph.states[index].parameters = std::move(values);
            graph.states[index].parameterSchema = std::move(schema);
            return *this;
        }
    };

    Row State(std::string id)
    {
        graph.states.emplace_back().id = std::move(id);
        return Row(graph, graph.states.size() - 1);
    }
    Transitions From(std::string id) { return Transitions(graph, std::move(id)); }
    Transitions AnyState() { return Transitions(graph, "*"); }
    character::AgentSettings& Agent() { return graph.agent; }
};

// 登録中だけ存在する定義。実行時のコールバックには this やシーンを保持しない。
class CharacterModule
{
public:
    virtual ~CharacterModule() = default;

    template<class T>
    static void Install(runtime::CharacterRegistry& registry)
    {
        T module;
        CharacterModule& base = module;
        base.destination = &registry;
        base.RegisterActions();
        base.RegisterBehaviors();
        base.RegisterConditions();
        base.RegisterStates();
        for (const auto& [id, graph] : base.graphs)
        {
            runtime::ValidateStructure(graph);
            if (registry.nativeGraphs.contains(id))
            {
                throw std::invalid_argument("Duplicate StateGraph " + id);
            }
        }
        for (const auto& [actor, id] : base.assignments)
        {
            if (registry.assignments.contains(actor))
            {
                throw std::invalid_argument("Duplicate StateMachine assignment: " + actor);
            }
        }
        registry.nativeGraphs.merge(base.graphs);
        registry.assignments.merge(base.assignments);
    }

protected:
    virtual void RegisterActions() {}
    virtual void RegisterBehaviors() {}
    virtual void RegisterConditions() {}
    virtual void RegisterStates() {}

    struct Assignment
    {
        CharacterModule& owner;
        std::string graph;
        Assignment& AssignTo(const std::string& actor)
        {
            if (!character::ValidId(actor) || !owner.assignments.emplace(actor, graph).second)
            {
                throw std::invalid_argument("Invalid or duplicate StateMachine assignment: " + actor);
            }
            return *this;
        }
    };

    template<class T>
    Assignment StateMachine(const std::string& id)
    {
        if (!graphs.emplace(id, T{}.Build(id)).second)
        {
            throw std::invalid_argument("Duplicate StateGraph " + id);
        }
        return {*this, id};
    }

    StateGraphBuilder Graph(const std::string& id, const std::string& initial)
    {
        auto [it, added] = graphs.try_emplace(id);
        if (!added)
        {
            throw std::invalid_argument("Duplicate StateGraph " + id);
        }
        it->second.id = id;
        it->second.initial = initial;
        return StateGraphBuilder(it->second);
    }

    runtime::CharacterRegistry& Registry() const { return *destination; }
    template<class T>
    void Action()
    {
        const T instance;
        const ActionDefinition& definition = instance;
        auto spec = definition.Definition();
        if constexpr (requires { typename T::SharedState; })
        {
            runtime::ResidentActions<typename T::SharedState>::template Add<T>(Registry(), std::move(spec));
            return;
        }
        else if constexpr (std::is_base_of_v<InstantAction, T>)
        {
            spec.handler = [](Character& body, const runtime::ActionRequest& request) {
                T action;
                return static_cast<InstantAction&>(action).Execute(body, request);
            };
        }
        else if constexpr (std::is_base_of_v<ServiceAction, T>)
        {
            spec.service = static_cast<const ServiceAction&>(instance).Service();
        }
        else
        {
            static_assert(std::is_base_of_v<toy::kit::Action, T>);
            spec.create = [] { return std::make_unique<T>(); };
        }
        Registry().RegisterAction(std::move(spec));
    }

    // C++ 実装と Lua 実装は Action とパラメーターを共有する。
    struct BehaviorBinding
    {
        runtime::CharacterRegistry::BehaviorSpec& spec;

        BehaviorBinding& Lua(std::string script)
        {
            if (!spec.script.empty() || !DefinitionPaths::ValidBehaviorScriptName(script))
            {
                throw std::invalid_argument("Invalid or duplicate Lua script: " + script);
            }
            spec.script = std::move(script);
            return *this;
        }

        BehaviorBinding& SignalSlot(std::string name, std::string label)
        {
            if (name.empty() || label.empty() || !spec.signalSlots.emplace(name, std::move(label)).second)
            {
                throw std::invalid_argument("Invalid or duplicate Signal slot: " + name);
            }
            return *this;
        }

        BehaviorBinding& Slot(std::string name, runtime::CharacterRegistry::ActionSlot slot)
        {
            if (name.empty() || !slot.Valid() || !spec.actionSlots.emplace(name, std::move(slot)).second)
            {
                throw std::invalid_argument("Invalid or duplicate Action slot: " + name);
            }
            return *this;
        }

        BehaviorBinding& Require(std::string action)
        {
            if (action.empty() || std::ranges::find(spec.requiredActions, action) != spec.requiredActions.end())
            {
                throw std::invalid_argument("Invalid or duplicate required Action: " + action);
            }
            spec.requiredActions.push_back(std::move(action));
            return *this;
        }

        BehaviorBinding& Defaults(character::BehaviorArgs values)
        {
            for (const auto& [key, value] : values)
            {
                if (key.empty() || !std::isfinite(value) || value < 0)
                {
                    throw std::invalid_argument("Invalid Behavior default: " + key);
                }
            }
            spec.defaults = std::move(values);
            return *this;
        }
    };

    struct LuaRegistration
    {
        runtime::CharacterRegistry& registry;
        std::string id;

        BehaviorBinding Script(std::string script)
        {
            runtime::CharacterRegistry::BehaviorSpec spec;
            BehaviorBinding{spec}.Lua(std::move(script));
            return {registry.RegisterDefinition(id, std::move(spec))};
        }
    };

    [[nodiscard]] LuaRegistration LuaBehavior(std::string id)
    {
        if (id.empty() || id.starts_with("ToyKit.Preset."))
        {
            throw std::invalid_argument("Invalid Lua Behavior " + id);
        }
        return {Registry(), std::move(id)};
    }

    template<class T>
    BehaviorBinding Behavior()
    {
        const T instance;
        const toy::kit::Behavior& definition = instance;
        const auto id = definition.Id();
        Registry().RegisterBehavior<T>(id, definition.RequiredActions());
        auto& spec = Registry().behaviors.at(id);
        spec.defaults = definition.Defaults();
        return {spec};
    }

    void Condition(const std::string& id, runtime::Condition test)
    {
        if (id.empty() || !test || !Registry().conditions.emplace(id, std::move(test)).second)
        {
            throw std::invalid_argument("Invalid or duplicate Condition " + id);
        }
    }

private:
    std::map<std::string, std::string> assignments;
    std::map<std::string, runtime::StateGraph> graphs;
    runtime::CharacterRegistry* destination{};
};

} // namespace toy::kit
