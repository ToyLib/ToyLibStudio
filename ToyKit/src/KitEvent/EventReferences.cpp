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
        case EventUse::SceneTransition:
        case EventUse::PhaseTransition:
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
        for (int i = 0; i < static_cast<int>(node.routes.size()); ++i)
        {
            const auto& route = node.routes[i];
            refs.push_back({route.when.event, EventUse::SceneTransition,
                            route.when.filter, route.when.count, {id,route.target,i}});
        }
    return refs;
}

std::vector<EventReference> CollectEventReferences(const PhaseDocument& document)
{
    std::vector<EventReference> refs;
    for (const auto& [id, phase] : document.phases)
        for (int i = 0; i < static_cast<int>(phase.transitions.size()); ++i)
        {
            const auto& route = phase.transitions[i];
            refs.push_back({route.when.event, EventUse::PhaseTransition,
                            route.when.filter, route.when.count, {id,route.next,i}});
        }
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
                refs.push_back({route.event, EventUse::Scenario, route.payload,
                                1, {id,{},static_cast<int>(i),scenario.eventID}});
        }
    return refs;
}

std::vector<EventReference> CollectEventReferences(const runtime::StateGraph& graph)
{
    std::vector<EventReference> refs;
    for (int i = 0; i < static_cast<int>(graph.transitions.size()); ++i)
    {
        const auto& row = graph.transitions[i];
        if (row.IsEvent())
            refs.push_back({row.name, EventUse::Slot, {}, 1, {row.from,row.to,i}});
    }
    return refs;
}
}
