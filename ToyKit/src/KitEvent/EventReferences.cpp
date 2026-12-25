#include "KitEvent/EventDocument.h"
#include "KitCore/FlowDefinition.h"
#include "KitPhase/PhaseDesc.h"
#include "KitScenario/ScenarioPlayer.h"
#include "KitCharacter/CharacterBehavior.h"

namespace toy::kit {
void EventReference::Validate(const EventRegistry& registry) const
{
    switch (use)
    {
        case EventUse::Transition: EventFilter{name, fields, count}.Validate(&registry); break;
        case EventUse::Scenario: EventRegistry::ValidateAddress(registry.Make(name, fields)); break;
        case EventUse::Signal:
        case EventUse::Slot: registry.Get(name); break;
    }
}

std::string EventReference::Issue(const EventRegistry& registry) const
{
    try { Validate(registry); return {}; }
    catch (const std::exception& e) { return e.what(); }
}

std::vector<EventReference> CollectEventReferences(const FlowDefinition& flow)
{
    std::vector<EventReference> refs;
    for (const auto& [id, node] : flow.scenes)
        for (const auto& route : node.routes)
            refs.push_back({route.when.event, id+" → "+route.target, EventUse::Transition,
                            route.when.filter, route.when.count});
    return refs;
}

std::vector<EventReference> CollectEventReferences(const PhaseDocument& document)
{
    std::vector<EventReference> refs;
    for (const auto& [id, phase] : document.phases)
        for (const auto& route : phase.transitions)
            refs.push_back({route.when.event, id+" → "+route.next, EventUse::Transition,
                            route.when.filter, route.when.count});
    return refs;
}

std::vector<EventReference> CollectEventReferences(const ScenarioDesc& scenario)
{
    std::vector<EventReference> refs;
    for (const auto& [id, line] : scenario.lines)
        for (size_t i = 0; i < line.routes.size(); ++i)
        {
            const auto& route = line.routes[i];
            if (!route.event.empty())
                refs.push_back({route.event, id+" #"+std::to_string(i+1), EventUse::Scenario, route.payload});
        }
    return refs;
}

std::vector<EventReference> CollectEventReferences(const runtime::StateGraph& graph)
{
    std::vector<EventReference> refs;
    for (const auto& row : graph.transitions)
        if (row.IsEvent())
            refs.push_back({row.name, row.from+" → "+row.to, EventUse::Slot, {}});
    return refs;
}
}
