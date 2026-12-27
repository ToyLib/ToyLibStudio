#include "KitPhase/PhaseDesc.h"
#include "KitEvent/EventDocument.h"
#include "KitScenario/ScenarioDesc.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

namespace toy::kit {

void PhaseDefinition::SetState(const std::string& id, SpawnerState state)
{
    if (state == SpawnerState::Inactive) spawners.erase(id);
    else spawners[id] = state;
}

void PhaseDefinition::SetState(const std::string& id, NPCState state)
{
    if (state == NPCState::Absent) npcs.erase(id);
    else npcs[id] = state;
}

void PhaseDesc::Rename(std::string from, std::string to)
{
    if (from == to) return;
    if (to.find_first_not_of(" \t\n\r") == std::string::npos || phases.contains(to))
        throw std::invalid_argument("Enter a unique phase ID.");
    phases.emplace(to, std::move(phases.at(from)));
    phases.erase(from);
    if (initial == from) initial = to;
    for (auto& [id, phase] : phases)
        for (auto& route : phase.transitions)
            if (route.next == from) route.next = to;
}

void PhaseDesc::Remove(const std::string& id)
{
    if (initial == id) throw std::invalid_argument("Choose another initial phase first.");
    for (const auto& [name, phase] : phases)
        for (const auto& route : phase.transitions)
            if (name != id && route.next == id)
                throw std::invalid_argument("Remove the incoming transition from " + name);
    phases.erase(id);
}

void PhaseDesc::Validate() const
{
    if (initial.empty() || !phases.contains(initial))
    {
        throw std::invalid_argument("invalid initial phase: " + initial);
    }
    for (const auto& [id, phase] : phases)
    {
        if (id.find_first_not_of(" \t\n\r") == std::string::npos)
        {
            throw std::invalid_argument("empty phase ID");
        }
        std::vector<EventFilter> seen;
        for (const auto& route : phase.transitions)
        {
            if (!phases.contains(route.next))
                throw std::invalid_argument("invalid transition in " + id + " -> " + route.next);
            route.when.Validate();
            if (std::ranges::find(seen, route.when) != seen.end())
                throw std::invalid_argument("duplicate transition in " + id);
            seen.push_back(route.when);
        }
        auto validateStates = [&](const auto& states, const auto& choices) {
            for (const auto& [target, state] : states)
            {
                if (target.empty() || std::ranges::none_of(choices, [&](const auto& entry) { return entry.second == state; }))
                {
                    throw std::invalid_argument("invalid spawn state in " + id + ": " + target);
                }
            }
        };
        if (const auto& time = phase.time)
        {
            if (time->hour < 0 || time->hour > 23 || time->minute < 0 || time->minute > 59 ||
                !std::isfinite(time->duration) || time->duration < 0)
                throw std::invalid_argument("invalid phase time in " + id);
        }
        if (phase.bgm && !phase.bgm->Valid())
            throw std::invalid_argument("invalid BGM in " + id);
        if (phase.weather && static_cast<size_t>(*phase.weather) >= std::size(WeatherNames))
            throw std::invalid_argument("invalid weather in " + id);
        validateStates(phase.spawners, SpawnerStates);
        validateStates(phase.npcs, NPCStates);
        bool hasStart = false;
        std::set<std::string> speakers;
        for (const auto& talk : phase.events)
        {
            if (talk.startDelay)
            {
                if (!talk.target.empty() || !talk.enabled || hasStart || talk.scenario.empty() || !std::isfinite(*talk.startDelay) || *talk.startDelay < 0)
                    throw std::invalid_argument("Invalid or duplicate PhaseStart in " + id);
                hasStart = true;
                continue;
            }
            if (talk.target.empty() || (!talk.enabled && !talk.scenario.empty())
                || !speakers.insert(talk.target).second)
                throw std::invalid_argument("Invalid or duplicate Interaction in " + id);
        }
    }
}

SpawnerState PhaseDefinition::Spawner(const std::string& id) const
{
    auto it = spawners.find(id);
    return it == spawners.end() ? SpawnerState::Inactive : it->second;
}

bool PhaseDefinition::Present(const std::string& id) const
{
    auto it = npcs.find(id);
    return it != npcs.end() && it->second == NPCState::Present;
}

std::optional<InteractionSpec> PhaseDefinition::InteractionFor(const std::string& target,
                                                               const InteractionSpec& base) const
{
    if (!Present(target)) return std::nullopt;
    for (const auto& row : events)
    {
        if (row.startDelay || row.target != target) continue;
        const InteractionOverride change{row.enabled, row.scenario};
        return ResolveInteraction(base, &change, target);
    }
    return ResolveInteraction(base, nullptr, target);
}

void PhaseDesc::ValidateInteractions(const std::map<std::string, InteractionSpec>& placements,
                                     const std::function<bool(const std::string&)>& hasScenario) const
{
    for (const auto& [id, phase] : phases)
    {
        for (const auto& row : phase.events)
            if (!row.startDelay && !placements.contains(row.target))
                throw std::invalid_argument(id + ": NPC has no interaction: " + row.target);
        for (const auto& [target, spec] : placements)
        {
            const auto resolved = phase.InteractionFor(target, spec);
            if (resolved && !hasScenario(resolved->talk.scenario))
                throw std::invalid_argument(id + ": Unknown scenario: " + resolved->talk.scenario);
        }
    }
}

void PhaseDesc::ValidateReferences(const std::vector<std::string>& spawnerIds,
                                       const std::vector<std::string>& npcIds,
                                       const std::function<bool(const std::string&)>& hasScenario) const
{
    auto validate = [&](const auto& ids, auto member, const char* key) {
        std::set<std::string> known;
        for (const auto& id : ids)
        {
            if (id.empty() || !known.insert(id).second)
                throw std::invalid_argument(std::string("Missing or duplicate Layout ID: ") + key + " " + id);
        }
        for (const auto& [name, phase] : phases)
        {
            for (const auto& [id, state] : phase.*member)
            {
                if (!known.contains(id))
                    throw std::invalid_argument(name + ": unknown " + key + " " + id);
            }
        }
    };
    validate(spawnerIds, &PhaseDefinition::spawners, "spawner");
    validate(npcIds, &PhaseDefinition::npcs, "NPC");
    for (const auto& [name, phase] : phases)
    {
        for (const auto& talk : phase.events)
        {
            if (!talk.scenario.empty() && !hasScenario(talk.scenario))
                throw std::invalid_argument(name + ": Unknown scenario: " + talk.scenario);
            if (!talk.startDelay && !phase.Present(talk.target))
                throw std::invalid_argument(name + ": Interaction requires Present NPC " + talk.target);
        }
    }
}

void PhaseDesc::ValidateDependencies(const EventRegistry& registry,
                                         const std::vector<std::string>& spawnerIds,
                                         const std::vector<std::string>& npcIds,
                                         const ScenarioResolver& resolve) const
{
    Validate();
    ValidateEventReferences(registry,*this);
    std::set<std::string> checked;
    ValidateReferences(spawnerIds,npcIds,[&](const std::string& id) {
        if (!checked.insert(id).second) return true;
        if (!resolve) return false;
        try
        {
            const auto scenario = resolve(id);
            if (scenario.eventID != id)
                throw std::invalid_argument("Mismatched scenario ID: " + scenario.eventID);
            scenario.Validate();
            ValidateEventReferences(registry,scenario);
        }
        catch (const std::exception& e)
        {
            throw std::invalid_argument("Scenario " + id + ": " + e.what());
        }
        return true;
    });
}

} // namespace toy::kit
