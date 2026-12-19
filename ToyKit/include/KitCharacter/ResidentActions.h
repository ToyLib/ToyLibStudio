#pragma once
#include "KitCharacter/CharacterRuntime.h"

namespace toy::kit::runtime {

// The catalog holds types only. Each runtime builds its own service and factories.
template<class Service>
class ResidentActions
{
    using Factory = std::unique_ptr<ActionInstance> (*)(Service&);
    std::vector<std::pair<std::string, Factory>> factories;
    CharacterRegistry& registry;
public:
    explicit ResidentActions(CharacterRegistry& registry) : registry(registry) {}

    template<class T>
    void Add(ActionSpec spec)
    {
        spec.catalogOngoing = true;
        const auto id = spec.id;
        registry.RegisterAction(std::move(spec));
        factories.emplace_back(id, [](Service& service) -> std::unique_ptr<ActionInstance> {
            return std::make_unique<T>(service);
        });
    }

    void Install(auto makeService)
    {
        if (registry.bind) throw std::logic_error("Resident already installed");
        registry.bind = [makeService, entries = factories](CharacterRegistry& bound, Application* app,
                                                           Character& body, const character::CharacterData& data) -> CharacterRegistry::Resident {
            std::shared_ptr<Service> service = makeService(app, body, data);
            if (!service) return {}; // Unbound actions are rejected if the character requests them.
            for (const auto& [id, factory] : entries)
                bound.actions.at(id).create = [service, factory] { return factory(*service); };
            return [service](float dt) { service->Update(dt); };
        };
    }
};

} // namespace toy::kit::runtime
