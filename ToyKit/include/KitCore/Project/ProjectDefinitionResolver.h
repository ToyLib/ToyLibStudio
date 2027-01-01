#pragma once
#include "KitCore/Project/DefinitionPaths.h"
#include "KitCore/Flow/FlowDefinition.h"
#include "KitCore/Project/ProjectDefaults.h"
#include "KitGameplay/Item/ItemCatalog.h"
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

// マウントした作品単位で定義を解決する。任意のカタログはゲーム側の要求時に読み込む。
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
