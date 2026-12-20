#pragma once
#include "KitCharacter/CharacterRegistry.h"

namespace toy::kit::runtime {

// 同じ状態型の技をひとつの binder に集める。カタログ生成時は型だけを保持する。
template<class State>
class ResidentActions
{
    using Factory = std::unique_ptr<ActionInstance> (*)(State&);
    std::vector<std::pair<std::string, Factory>> factories;

    static ResidentActions& Group(CharacterRegistry& registry)
    {
        for (auto& bind : registry.binders)
        {
            if (auto* group = bind.target<ResidentActions>())
            {
                return *group;
            }
        }
        registry.binders.emplace_back(ResidentActions{});
        return *registry.binders.back().target<ResidentActions>();
    }

public:
    template<class T>
    static void Add(CharacterRegistry& registry, ActionSpec spec)
    {
        spec.catalogOngoing = true;
        const auto id = spec.id;
        registry.RegisterAction(std::move(spec));
        Group(registry).factories.emplace_back(id, [](State& state) -> std::unique_ptr<ActionInstance> {
            auto action = std::make_unique<T>();
            action->Bind(state);
            return action;
        });
    }

    // 個体生成時に一度だけ呼ぶ。技の終了後も状態と更新処理を保持する。
    CharacterRegistry::Resident operator()(CharacterRegistry& bound, Application* app, Character& body,
                                            const character::CharacterData& data) const
    {
        auto state = State::Create(app, body, data);
        if (!state)
        {
            return {};
        }
        for (const auto& [id, factory] : factories)
        {
            bound.actions.at(id).create = [state, factory] { return factory(*state); };
        }
        return {state, [state](float dt) { state->Update(dt); }};
    }
};

} // namespace toy::kit::runtime
