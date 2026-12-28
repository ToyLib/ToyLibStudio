#pragma once
#include "KitCharacter/Module/CharacterRegistry.h"

namespace toy::kit::runtime {

// 同じ状態型の技をひとつの binder に集める。カタログ生成時は型だけを保持する。
template<class State>
class ResidentActions
{
    using Factory = std::unique_ptr<ActionInstance> (*)(State&);
    std::vector<std::pair<std::string, Factory>> factories;
    using Configure = std::function<void(CharacterRegistry&, const CharacterDesc&, std::shared_ptr<State>)>;
    std::vector<Configure> configurations;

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

    // 標準 Action の演出にも個体専用の状態を渡す。カタログや他の個体には反映しない。
    static void OnBind(CharacterRegistry& registry, Configure configure)
    {
        Group(registry).configurations.push_back(std::move(configure));
    }

    // 個体生成時に一度だけ呼ぶ。技の終了後も状態と更新処理を保持する。
    CharacterRegistry::Resident operator()(CharacterRegistry& bound, Application* app, Character& body,
                                            const CharacterDesc& data) const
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
        for (const auto& configure : configurations)
        {
            configure(bound, data, state);
        }
        return {state, [state](float dt) { state->Update(dt); }};
    }
};

} // namespace toy::kit::runtime
