#include "KitScenario/Phase/PhaseDesc.h"
#include "KitEvent/EventDocument.h"
#include "KitScenario/ScenarioDesc.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

namespace toy::kit {

std::vector<std::string> PhaseDesc::ProgressionOrder() const
{
    std::vector<std::string> order;
    std::set<std::string> visited;
    std::set<std::string> destinations;
    for (const auto& [id, phase] : phases)
    {
        for (const auto& route : phase.transitions)
        {
            destinations.insert(route.next);
        }
    }

    // 逆順に探索して帰りがけ順を反転し、分岐の合流先を各経路の後に置く。
    auto visit = [&](auto& self, const std::string& id) -> void
    {
        const auto it = phases.find(id);
        if (it == phases.end() || !visited.insert(id).second)
        {
            return;
        }
        const auto& routes = it->second.transitions;
        for (auto route = routes.rbegin(); route != routes.rend(); ++route)
        {
            self(self, route->next);
        }
        order.push_back(id);
    };
    auto append = [&](const std::string& id)
    {
        const auto start = order.size();
        visit(visit, id);
        std::reverse(order.begin() + start, order.end());
    };
    append(initial);
    // 別シーンから戻った際の入口を先に扱い、最後に独立した循環を拾う。
    for (const auto& [id, phase] : phases)
    {
        if (!destinations.contains(id))
        {
            append(id);
        }
    }
    for (const auto& [id, phase] : phases)
    {
        append(id);
    }
    return order;
}

std::string PhaseDefinition::ScenarioAfterCut(const std::string& cut) const
{
    for (const auto& route : transitions)
    {
        if (!cut.empty() && route.afterCut == cut)
        {
            const auto it = route.when.filter.find("eventID");
            if (it != route.when.filter.end())
            {
                if (const auto* scenario = std::get_if<std::string>(&it->second))
                {
                    return *scenario;
                }
            }
        }
    }
    return {};
}

EventFilter PhaseScenario::SlotFilter() const
{
    if (startDelay || target.empty() || scenario.empty() || playerRole.empty()
        || playerRole == target || signal != Events::Interaction::Activated)
    {
        throw std::invalid_argument("Invalid StartScenario slot: " + target);
    }
    return {signal, {{"placementId", target}}};
}

void PhaseDefinition::SetState(const std::string& id, SpawnerState state)
{
    if (state == SpawnerState::Inactive)
    {
        spawners.erase(id);
    }
    else
    {
        spawners[id] = state;
    }
}

void PhaseDefinition::SetState(const std::string& id, NPCState state)
{
    if (state != NPCState::Present)
    {
        interactions.erase(id);
    }
    if (state == NPCState::Absent)
    {
        npcs.erase(id);
    }
    else
    {
        npcs[id] = state;
    }
}

void PhaseDesc::Rename(std::string from, std::string to)
{
    if (from == to)
    {
        return;
    }
    if (to.find_first_not_of(" \t\n\r") == std::string::npos || phases.contains(to))
    {
        throw std::invalid_argument("Enter a unique phase ID.");
    }
    phases.emplace(to, std::move(phases.at(from)));
    phases.erase(from);
    if (initial == from)
    {
        initial = to;
    }
    for (auto& [id, phase] : phases)
    {
        for (auto& route : phase.transitions)
        {
            if (route.next == from)
            {
                route.next = to;
            }
        }
    }
}

void PhaseDesc::Remove(const std::string& id)
{
    if (initial == id)
    {
        throw std::invalid_argument("Choose another initial phase first.");
    }
    for (const auto& [name, phase] : phases)
    {
        for (const auto& route : phase.transitions)
        {
            if (name != id && route.next == id)
            {
                throw std::invalid_argument("Remove the incoming transition from " + name);
            }
        }
    }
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
        if (static_cast<size_t>(phase.type) >= kPhaseTypeNames.size())
        {
            throw std::invalid_argument("invalid phase type: " + id);
        }
        std::set<std::string> cuts;
        std::vector<const PhaseTransition*> seen;
        for (const auto& route : phase.transitions)
        {
            if (!phases.contains(route.next))
            {
                throw std::invalid_argument("invalid transition in " + id + " -> " + route.next);
            }
            route.when.Validate();
            if ((route.matchAny && route.conditions.empty()) ||
                (!route.conditions.empty() && (!route.objective.empty() || !route.afterCut.empty())))
            {
                throw std::invalid_argument("invalid progress conditions in " + id);
            }
            for (const auto& condition : route.conditions)
            {
                if (condition.key.find_first_not_of(" \t\r\n") == std::string::npos)
                {
                    throw std::invalid_argument("empty condition reference in " + id);
                }
                if (condition.IsObjective())
                {
                    using Comparison = ProgressCondition::Comparison;
                    if ((condition.comparison != Comparison::Set && condition.comparison != Comparison::Unset) ||
                        condition.value != 0 || std::ranges::find(phase.transitions, condition.key,
                            &PhaseTransition::objective) == phase.transitions.end())
                    {
                        throw std::invalid_argument(id + ": Invalid objective condition: " + condition.key);
                    }
                }
            }
            if (!route.afterCut.empty() &&
                (route.when.event != Events::Scenario::Finished || route.when.count != 1 ||
                 route.when.filter.size() != 1 || phase.ScenarioAfterCut(route.afterCut).empty() ||
                 !cuts.insert(route.afterCut).second))
            {
                throw std::invalid_argument("Invalid afterCut in " + id + ": " + route.afterCut);
            }
            // 暗転したまま同一シーン内で遷移すると、次の画面演出まで黒が残る。
            // シーン移動と、黒背景の章タイトルは対象外。
            if (route.when.event == Events::Phase::ScreenFinished)
            {
                if (!phase.screen)
                {
                    throw std::invalid_argument("Missing screen for ScreenFinished in " + id);
                }
                const auto& next = phases.at(route.next).screen;
                if (phase.screen->title.empty() && phase.screen->fadeIn == 0.f &&
                    (!next || (next->title.empty() && next->fadeIn == 0.f)))
                {
                    throw std::invalid_argument("Missing fade-in after blackout: " + id + " -> " + route.next);
                }
            }
            if (!route.spawner.empty() && (route.objective.empty() || phase.Spawner(route.spawner) != SpawnerState::Once
                || route.when.event != "Character.Died" || route.when.count != 1))
            {
                throw std::invalid_argument("invalid Once objective in " + id);
            }
            if (!route.objective.empty())
            {
                if (route.objective.find_first_not_of(" \t\r\n") == std::string::npos)
                {
                    throw std::invalid_argument("blank objective in " + id);
                }
                for (const auto& other : phase.transitions)
                {
                    if (&other != &route && !other.objective.empty()
                        && (other.objective == route.objective || other.next != route.next
                            || (!route.spawner.empty() && other.spawner == route.spawner)))
                    {
                        throw std::invalid_argument("conflicting objectives in " + id);
                    }
                }
                continue;
            }
            if (std::ranges::any_of(seen, [&](const auto* previous)
            {
                return previous->when == route.when && (previous->conditions.empty() ||
                    (previous->conditions == route.conditions && previous->matchAny == route.matchAny));
            }))
            {
                throw std::invalid_argument("duplicate transition in " + id);
            }
            seen.push_back(&route);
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
            {
                throw std::invalid_argument("invalid phase time in " + id);
            }
        }
        if (const auto& screen = phase.screen)
        {
            for (float seconds : {screen->fadeOut, screen->blackout, screen->fadeIn, screen->hold})
            {
                if (!std::isfinite(seconds) || seconds < 0.f)
                {
                    throw std::invalid_argument("Invalid screen duration in " + id);
                }
            }
            if (screen->fontSize < 1 || screen->fontSize > 256 ||
                !std::ranges::all_of(screen->color, [](float c) { return c >= 0.f && c <= 1.f; }))
            {
                throw std::invalid_argument("Invalid title style in " + id);
            }
        }
        if (phase.bgm && !phase.bgm->Valid())
        {
            throw std::invalid_argument("invalid BGM in " + id);
        }
        if (!std::isfinite(phase.weatherFadeSec) || phase.weatherFadeSec < 0.f)
        {
            throw std::invalid_argument("invalid weather fade duration in " + id);
        }
        if (phase.weather && static_cast<size_t>(*phase.weather) >= std::size(WeatherNames))
        {
            throw std::invalid_argument("invalid weather in " + id);
        }
        validateStates(phase.spawners, SpawnerStates);
        validateStates(phase.npcs, NPCStates);
        for (const auto& [target, enabled] : phase.interactions)
        {
            if (target.empty())
            {
                throw std::invalid_argument("Empty interaction key in " + id + ": " + target);
            }
        }
        bool hasStart = false;
        std::set<std::string> speakers;
        for (const auto& trigger : phase.events)
        {
            if (trigger.startDelay)
            {
                if (!cuts.empty())
                {
                    throw std::invalid_argument("PhaseStart conflicts with afterCut in " + id);
                }
                if (!trigger.target.empty() || hasStart || trigger.scenario.empty() || !std::isfinite(*trigger.startDelay) || *trigger.startDelay < 0)
                {
                    throw std::invalid_argument("Invalid or duplicate PhaseStart in " + id);
                }
                hasStart = true;
                continue;
            }
            trigger.SlotFilter();
            if (!speakers.insert(trigger.target).second)
            {
                throw std::invalid_argument("Duplicate StartScenario slot in " + id + ": " + trigger.target);
            }
        }
    }

    // 達成済みの Once 目標だけで循環すると、入場通知だけで遷移し続ける。
    for (const auto& [start, definition] : phases)
    {
        std::set<std::string> visited;
        std::set<std::string> groups;
        auto current = start;
        while (visited.insert(current).second)
        {
            std::string next;
            for (const auto& route : phases.at(current).transitions)
            {
                if (route.objective.empty())
                {
                    continue;
                }
                if (route.spawner.empty())
                {
                    next.clear();
                    break;
                }
                groups.insert(route.spawner);
                next = route.next;
            }
            if (next.empty())
            {
                break;
            }
            if (next == start)
            {
                const bool retained = std::ranges::all_of(visited, [&](const auto& id)
                {
                    return std::ranges::all_of(groups, [&](const auto& group)
                    {
                        const auto state = phases.at(id).Spawner(group);
                        return state == SpawnerState::Once || state == SpawnerState::Paused;
                    });
                });
                if (retained)
                {
                    throw std::invalid_argument("Cyclic Once objectives in " + start);
                }
                break;
            }
            current = next;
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

bool PhaseDefinition::CanConfigureInteraction(const std::string& target, const std::string& objectType) const
{
    return !target.empty() && (!objectType.empty() || Present(target));
}

void PhaseDefinition::SetInteractionEnabled(const std::string& target, const InteractionSpec& base,
                                            bool enabled, const std::string& type)
{
    if (!CanConfigureInteraction(target, type))
    {
        throw std::invalid_argument("Invalid interaction target: " + target);
    }
    const bool inherited = !type.empty() && target != type
        ? InteractionEnabled(type, base, type) : base.enabled;
    if (enabled == inherited)
    {
        interactions.erase(target);
    }
    else
    {
        interactions[target] = enabled;
    }
}

bool PhaseDefinition::InteractionEnabled(const std::string& target, const InteractionSpec& base,
                                         const std::string& type) const
{
    if (!CanConfigureInteraction(target, type))
    {
        return false;
    }
    if (auto it = interactions.find(target); it != interactions.end())
    {
        return it->second;
    }
    if (!type.empty())
    {
        if (auto it = interactions.find(type); it != interactions.end())
        {
            return it->second;
        }
    }
    return base.enabled;
}

void PhaseDesc::ValidateInteractions(const std::map<std::string, InteractionSpec>& placements,
                                     const std::map<std::string, std::string>& objectTypes,
                                     const std::function<bool(const std::string&)>& hasScenario) const
{
    for (const auto& [id, phase] : phases)
    {
        for (const auto& [target, enabled] : phase.interactions)
        {
            const auto type = objectTypes.find(target);
            if (!placements.contains(target) || !phase.CanConfigureInteraction(target, type == objectTypes.end() ? "" : type->second))
            {
                throw std::invalid_argument(id + ": Invalid interaction placement: " + target);
            }
        }
        for (const auto& route : phase.transitions)
        {
            if (route.objective.empty() || route.when.event != Events::Interaction::Activated)
            {
                continue;
            }
            auto filter = route.when.filter.find("placementId");
            if (filter != route.when.filter.end() && !placements.contains(std::get<std::string>(filter->second)))
            {
                throw std::invalid_argument(id + ": Unknown objective placement " + route.objective);
            }
        }
        for (const auto& row : phase.events)
        {
            if (row.startDelay)
            {
                continue;
            }
            auto it = placements.find(row.target);
            if (it == placements.end() || it->second.signal != row.signal)
            {
                throw std::invalid_argument(id + ": Missing signal source: " + row.target);
            }
            it->second.Validate();
            if (!hasScenario(row.scenario))
            {
                throw std::invalid_argument(id + ": Unknown scenario: " + row.scenario);
            }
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
            {
                throw std::invalid_argument(std::string("Missing or duplicate Layout ID: ") + key + " " + id);
            }
        }
        for (const auto& [name, phase] : phases)
        {
            for (const auto& [id, state] : phase.*member)
            {
                if (!known.contains(id))
                {
                    throw std::invalid_argument(name + ": unknown " + key + " " + id);
                }
            }
        }
    };
    validate(spawnerIds, &PhaseDefinition::spawners, "spawner");
    validate(npcIds, &PhaseDefinition::npcs, "NPC");
    for (const auto& [name, phase] : phases)
    {
        for (const auto& [target, enabled] : phase.interactions)
        {
            if (std::ranges::find(npcIds, target) != npcIds.end() && !phase.Present(target))
            {
                throw std::invalid_argument(name + ": Interaction requires Present NPC " + target);
            }
        }
        for (const auto& route : phase.transitions)
        {
            if (!route.afterCut.empty() && !hasScenario(phase.ScenarioAfterCut(route.afterCut)))
            {
                throw std::invalid_argument(name + ": Unknown scenario after " + route.afterCut);
            }
        }
        for (const auto& trigger : phase.events)
        {
            if (!trigger.scenario.empty() && !hasScenario(trigger.scenario))
            {
                throw std::invalid_argument(name + ": Unknown scenario: " + trigger.scenario);
            }
            if (!trigger.startDelay && !phase.Present(trigger.target))
            {
                throw std::invalid_argument(name + ": Interaction requires Present NPC " + trigger.target);
            }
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
    for (const auto& [id, phase] : phases)
    {
        for (const auto& route : phase.transitions)
        {
            for (const auto& condition : route.conditions)
            {
                if (!condition.IsObjective() && !registry.ProgressKeys().contains(condition.key))
                {
                    throw std::invalid_argument(id + ": Unknown progress key: " + condition.key);
                }
            }
        }
    }
    std::set<std::string> checked;
    ValidateReferences(spawnerIds,npcIds,[&](const std::string& id) {
        if (!checked.insert(id).second)
        {
            return true;
        }
        if (!resolve)
        {
            return false;
        }
        try
        {
            const auto scenario = resolve(id);
            if (scenario.eventID != id)
            {
                throw std::invalid_argument("Mismatched scenario ID: " + scenario.eventID);
            }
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
