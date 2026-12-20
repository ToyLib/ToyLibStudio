#pragma once
#include "KitCharacter/CharacterRegistry.h"

namespace toy::kit {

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
    void Action(runtime::ActionSpec spec) { Registry().RegisterAction(std::move(spec)); }

    template<class T>
    void Behavior(const std::string& id, std::vector<std::string> required,
                  character::BehaviorArgs defaults = {})
    {
        Registry().RegisterBehavior<T>(id, std::move(required));
        Registry().behaviors.at(id).defaults = std::move(defaults);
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
