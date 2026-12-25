#include "KitEvent/EventDocument.h"
#include "KitCore/FlowDefinition.h"
#include "KitPhase/PhaseDesc.h"
#include "KitScenario/ScenarioPlayer.h"
#include "KitCharacter/CharacterBehavior.h"

namespace toy::kit {
void ValidateEventReferences(const EventRegistry& registry, const FlowDefinition& flow)
{
    for (const auto& [id, node] : flow.scenes)
        for (const auto& route : node.routes) route.when.Validate(&registry);
}

void ValidateEventReferences(const EventRegistry& registry, const PhaseDocument& document)
{
    for (const auto& [id, phase] : document.phases)
        for (const auto& route : phase.transitions) route.when.Validate(&registry);
}

void ValidateEventReferences(const EventRegistry& registry, const ScenarioDesc& scenario)
{
    for (const auto& [id, line] : scenario.lines)
        for (const auto& route : line.routes)
            if (!route.event.empty()) registry.Validate(registry.Make(route.event, route.payload));
}

void ValidateEventReferences(const EventRegistry& registry, const runtime::StateGraph& graph)
{
    for (const auto& row : graph.transitions)
        if (row.condition.starts_with(runtime::EventPrefix))
            registry.Get(row.condition.substr(runtime::EventPrefix.size()));
}
}
