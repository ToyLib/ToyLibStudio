#include "KitEvent/EventDocument.h"
#include "KitWorld/Object/ObjectDesc.h"
#include "KitCore/Flow/FlowDocument.h"
#include "KitScenario/Phase/PhaseDesc.h"
#include "KitScenario/ScenarioDesc.h"
#include "KitCharacter/Behavior/CharacterBehavior.h"

namespace toy::kit {
void EventReference::Validate(const EventRegistry& registry) const
{
    switch (use)
    {
        case EventUse::SceneSlot:
            SceneSlotDesc{{name, fields, count}}.Validate(&registry);
            break;
        case EventUse::SceneTransition:
        case EventUse::PhaseTransition: EventFilter{name, fields, count}.Validate(&registry); break;
        case EventUse::Scenario: registry.Make(EventEmissionDesc{name,fields,scope}); break;
        case EventUse::Signal:
            if (const auto& desc = registry.Get(name); scope == EventScope::Self && !desc.SupportsSelfSignal())
            {
                throw std::invalid_argument("Invalid Self signal: " + name);
            }
            break;
        case EventUse::Slot: registry.Get(name); break;
    }
}

std::string EventReference::Issue(const EventRegistry& registry) const
{
    try { Validate(registry); return {}; }
    catch (const std::exception& e) { return e.what(); }
}

std::vector<EventReference> CollectEventReferences(const ObjectDesc& data)
{
    if (!data.interaction)
    {
        return {};
    }
    return {{data.interaction->signal, EventUse::Signal, {{"itemId", data.interaction->itemId}}, 1,
             {data.id, "Collect", 0}, EventScope::Scene}};
}

std::vector<EventReference> CollectEventReferences(const CharacterDesc& data)
{
    std::vector<EventReference> refs;
    if (data.interaction)
    {
        refs.push_back({data.interaction->signal, EventUse::Signal, {}, 1, {data.id, "Interaction", 0}});
    }
    int index = 0;
    for (const auto& slot : data.sceneSlots)
    {
        const auto source = slot.source.kind == SourceKind::Self ? "Self" :
            slot.source.kind == SourceKind::All ? "*" :
            slot.source.kind == SourceKind::Placement ? "Placement/" + slot.source.id : slot.source.id;
        refs.push_back({slot.when.event, EventUse::SceneSlot, slot.when.filter, slot.when.count,
                        {data.id, source, index++}, EventScope::Scene});
    }
    return refs;
}

static std::vector<EventReference> FlowReferences(const auto& flow)
{
    std::vector<EventReference> refs;
    for (const auto& [id, node] : flow.scenes)
    {
        for (int i = 0; i < static_cast<int>(node.routes.size()); ++i)
        {
            const auto& route = node.routes[i];
            refs.push_back({route.when.event, EventUse::SceneTransition,
                            route.when.filter, route.when.count, {id,route.target,i}});
        }
    }
    return refs;
}

std::vector<EventReference> CollectEventReferences(const FlowDefinition& flow)
{
    return FlowReferences(flow);
}

std::vector<EventReference> CollectEventReferences(const FlowDocument& flow)
{
    return FlowReferences(flow);
}

std::vector<EventReference> CollectEventReferences(const PhaseDesc& document)
{
    std::vector<EventReference> refs;
    for (const auto& [id, phase] : document.phases)
    {
        for (int i = 0; i < static_cast<int>(phase.events.size()); ++i)
        {
            const auto& row = phase.events[i];
            if (!row.startDelay)
            {
                refs.push_back({row.signal, EventUse::SceneSlot, row.SlotFilter().filter, 1,
                                {id, row.target, i}, EventScope::Scene});
            }
        }
    }
    for (const auto& [id, phase] : document.phases)
    {
        for (int i = 0; i < static_cast<int>(phase.transitions.size()); ++i)
        {
            const auto& route = phase.transitions[i];
            refs.push_back({route.when.event, EventUse::PhaseTransition,
                            route.when.filter, route.when.count, {id,route.next,i}});
        }
    }
    return refs;
}

std::vector<EventReference> CollectEventReferences(const ScenarioDesc& scenario)
{
    std::vector<EventReference> refs;
    for (const auto& [id, line] : scenario.lines)
    {
        for (size_t i = 0; i < line.routes.size(); ++i)
        {
            const auto& route = line.routes[i];
            if (route.emission)
            {
                refs.push_back({route.emission->event, EventUse::Scenario, route.emission->payload,
                                1, {id,{},static_cast<int>(i),scenario.eventID},route.emission->scope});
            }
        }
    }
    return refs;
}

std::vector<EventReference> CollectEventReferences(const runtime::StateGraph& graph)
{
    std::vector<EventReference> refs;
    for (const auto& state : graph.states)
    {
        for (const auto& [slot, name] : state.signalBindings)
        {
            refs.push_back({name, EventUse::Signal, {}, 1, {state.id, slot}, EventScope::Self});
        }
    }
    for (int i = 0; i < static_cast<int>(graph.transitions.size()); ++i)
    {
        const auto& row = graph.transitions[i];
        if (row.IsEvent())
        {
            refs.push_back({row.name, EventUse::Slot, {}, 1, {row.from,row.to,i}});
        }
    }
    return refs;
}
}
