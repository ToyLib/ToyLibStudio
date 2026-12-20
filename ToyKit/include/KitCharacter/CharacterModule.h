#pragma once
#include "KitCharacter/ResidentActions.h"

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

class InstantAction : public ActionDefinition
{
public:
    virtual bool Execute(Character&, const runtime::ActionRequest&) = 0;
};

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
    Character* body = nullptr;
    bool completed = false;

    void Start(Character& actor, const runtime::ActionRequest&) final
    {
        body = &actor;
        Start();
    }
    runtime::ActionStatus Update(Character&, float dt) final
    {
        if (!completed) Update(dt);
        return completed ? runtime::ActionStatus::Completed : runtime::ActionStatus::Running;
    }
};

class Behavior : public runtime::Behavior
{
public:
    virtual std::string Id() const = 0;
    virtual std::vector<std::string> RequiredActions() const = 0;
    virtual character::BehaviorArgs Defaults() const { return {}; }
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
    }

protected:
    virtual void RegisterActions() {}
    virtual void RegisterBehaviors() {}
    virtual void RegisterConditions() {}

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
            spec.handler = [](Character& body, const runtime::ActionRequest& request) {
                T action;
                return static_cast<InstantAction&>(action).Execute(body, request);
            };
        else if constexpr (std::is_base_of_v<ServiceAction, T>)
            spec.service = static_cast<const ServiceAction&>(instance).Service();
        else
        {
            static_assert(std::is_base_of_v<toy::kit::Action, T>);
            spec.create = [] { return std::make_unique<T>(); };
        }
        Registry().RegisterAction(std::move(spec));
    }

    template<class T>
    void Behavior()
    {
        const T instance;
        const toy::kit::Behavior& definition = instance;
        const auto id = definition.Id();
        Registry().RegisterBehavior<T>(id, definition.RequiredActions());
        Registry().behaviors.at(id).defaults = definition.Defaults();
    }

    void Condition(const std::string& id, runtime::Condition test)
    {
        if (id.empty() || !test || !Registry().conditions.emplace(id, std::move(test)).second)
            throw std::invalid_argument("Invalid or duplicate Condition " + id);
    }

private:
    runtime::CharacterRegistry* destination = nullptr;
};

} // namespace toy::kit
