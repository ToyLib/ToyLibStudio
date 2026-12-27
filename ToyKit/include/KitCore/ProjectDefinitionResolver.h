#pragma once
#include "KitCore/DefinitionPaths.h"
#include "KitCore/FlowDefinition.h"
#include "KitCore/ProjectDefaults.h"
#include "KitItem/ItemCatalog.h"
#include <memory>
#include <optional>
#include <stdexcept>

namespace toy::kit {
struct StartupError : std::runtime_error
{
    std::string stage;
    StartupError(std::string stage, const std::string& cause)
        : std::runtime_error(stage + ": " + cause), stage(std::move(stage)) {}
};

// One mounted project. Optional catalogs are requested by the game, never by the engine.
class ProjectDefinitionResolver
{
public:
    explicit ProjectDefinitionResolver(DefinitionPaths paths) : paths(std::move(paths)) {}
    const DefinitionPaths& Paths() const { return paths; }
    ProjectDefaults Defaults() const;
    void RegisterEvents(EventRegistry& registry) const;
    std::optional<FlowDefinition> Flow(const EventRegistry& registry) const;
    std::shared_ptr<const ItemCatalog> Items();
private:
    DefinitionPaths paths;
    std::shared_ptr<const ItemCatalog> items;
};
}
