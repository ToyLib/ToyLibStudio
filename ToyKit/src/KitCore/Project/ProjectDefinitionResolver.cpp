#include "KitCore/Project/ProjectDefinitionResolver.h"
#include "KitCore/Project/ProjectDefaultsJson.h"
#include "KitEvent/EventDocument.h"
#include "KitGameplay/Item/ItemJson.h"
#include "../Flow/FlowLoading.h"

namespace toy::kit {
ProjectDefaults ProjectDefinitionResolver::Defaults() const { return LoadProjectDefaults(paths); }

void ProjectDefinitionResolver::RegisterEvents(EventRegistry& registry) const
{
    RegisterProjectEvents(registry, paths);
}

std::optional<FlowDefinition> ProjectDefinitionResolver::Flow(const EventRegistry& registry) const
{
    if (!paths.Enabled())
    {
        return std::nullopt;
    }
    const auto file = paths.Source(DefinitionPaths::Flow());
    try { return detail::LoadFlowFile(file, &registry); }
    catch (const std::exception& e) { throw StartupError(file.string(), e.what()); }
}

std::shared_ptr<const ItemCatalog> ProjectDefinitionResolver::Items()
{
    if (!items)
    {
        try { items = std::make_shared<const ItemCatalog>(LoadItemCatalog(paths)); }
        catch (const std::exception& e) { throw StartupError("Items", e.what()); }
    }
    return items;
}
}
