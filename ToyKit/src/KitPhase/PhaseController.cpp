#include "KitPhase/PhaseController.h"
#include "../JsonKeys.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <limits>
#include <utility>

namespace toy::kit {
namespace {
using Json = nlohmann::json;
using detail::CheckKeys;

std::string Name(const Json& object, const char* key)
{
    auto name = object.at(key).get<std::string>();
    if (name.empty())
    {
        throw std::invalid_argument(std::string("empty ") + key);
    }
    return name;
}

const Json& List(const Json& object, const char* key)
{
    static const Json empty = Json::array();
    const auto& list = object.contains(key) ? object.at(key) : empty;
    if (!list.is_array())
    {
        throw std::invalid_argument(std::string("expected array: ") + key);
    }
    return list;
}

template<class State>
void ReadStates(const Json& phase, const char* key, std::map<std::string, State>& result,
                const auto& choices)
{
    if (!phase.contains(key)) return;
    const auto& states = phase.at(key);
    if (!states.is_object()) throw std::invalid_argument(std::string("expected object: ") + key);
    for (const auto& [id, value] : states.items())
    {
        const auto& name = value.get_ref<const std::string&>();
        auto it = std::ranges::find_if(choices, [&](const auto& choice) { return choice.first == name; });
        if (id.empty() || it == choices.end())
        {
            throw std::invalid_argument(std::string("invalid state in ") + key + ": " + id);
        }
        result.emplace(id, it->second);
    }
}
} // namespace

PhaseDocument ReadPhases(const std::filesystem::path& file)
{
    std::ifstream input(file);
    if (!input)
    {
        throw std::runtime_error("cannot open " + file.string());
    }
    return ParsePhases(std::string(std::istreambuf_iterator<char>(input), {}));
}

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

void PhaseDocument::Rename(std::string from, std::string to)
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

void PhaseDocument::Remove(const std::string& id)
{
    if (initial == id) throw std::invalid_argument("Choose another initial phase first.");
    for (const auto& [name, phase] : phases)
        for (const auto& route : phase.transitions)
            if (name != id && route.next == id)
                throw std::invalid_argument("Remove the incoming transition from " + name);
    phases.erase(id);
}

std::string PhasesJson(const PhaseDocument& document)
{
    document.Validate();
    Json root{{"initial", document.initial}};
    for (const auto& [id, phase] : document.phases)
    {
        auto& value = root["phases"][id] = Json::object();
        auto write = [&](const char* key, const auto& states, const auto& names) {
            for (const auto& [target, state] : states)
                for (const auto& [name, candidate] : names)
                    if (state == candidate) value[key][target] = name;
        };
        write("spawners", phase.spawners, SpawnerStates);
        write("npcs", phase.npcs, NPCStates);
        for (const auto& talk : phase.events)
        {
            value["events"].push_back({{"trigger","Talk"}, {"target",talk.target},
                {"scenario",talk.scenario}, {"playerRole",talk.playerRole}, {"prompt",talk.prompt},
                {"radius",talk.radius}, {"requireGrounded",talk.requireGrounded}});
        }
        for (const auto& route : phase.transitions)
        {
            Json item{{"next",route.next}};
            if (route.enemyDefeats) item["enemyDefeats"] = *route.enemyDefeats;
            else item["signal"] = route.signal;
            value["transitions"].push_back(std::move(item));
        }
    }
    return root.dump(2);
}

PhaseDocument ParsePhases(const std::string& json)
{
    const auto root = Json::parse(json);
    CheckKeys(root, {"initial", "phases"});
    PhaseDocument document;
    document.initial = Name(root, "initial");
    const auto& phases = root.at("phases");
    if (!phases.is_object())
    {
        throw std::invalid_argument("phases must be an object");
    }
    for (const auto& [id, value] : phases.items())
    {
        CheckKeys(value, {"spawners", "npcs", "events", "transitions"});
        auto& phase = document.phases[id];
        ReadStates(value, "spawners", phase.spawners, SpawnerStates);
        ReadStates(value, "npcs", phase.npcs, NPCStates);
        for (const auto& event : List(value, "events"))
        {
            CheckKeys(event, {"trigger", "target", "scenario", "playerRole", "radius", "prompt", "requireGrounded"});
            PhaseTalk talk{Name(event, "target"), Name(event, "scenario"), Name(event, "playerRole"),
                           Name(event, "prompt"), event.value("radius", 2.f), event.value("requireGrounded", false)};
            if (Name(event, "trigger") != "Talk")
            {
                throw std::invalid_argument("invalid Talk event in " + id);
            }
            phase.events.push_back(std::move(talk));
        }
        for (const auto& route : List(value, "transitions"))
        {
            const auto next = Name(route, "next");
            if (route.contains("signal"))
            {
                CheckKeys(route, {"signal", "next"});
                phase.transitions.push_back({next, Name(route, "signal"), {}});
            }
            else
            {
                CheckKeys(route, {"enemyDefeats", "next"});
                const auto& count = route.at("enemyDefeats");
                if (!count.is_number_integer() || count < 1 || count > std::numeric_limits<int>::max())
                {
                    throw std::invalid_argument("invalid or duplicate enemyDefeats in " + id);
                }
                phase.transitions.push_back({next, {}, count.get<int>()});
            }
        }
    }
    document.Validate();
    return document;
}

void PhaseDocument::Validate() const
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
        std::set<std::string> signals;
        bool hasDefeat = false;
        for (const auto& route : phase.transitions)
        {
            if (!phases.contains(route.next))
                throw std::invalid_argument("invalid transition in " + id + " -> " + route.next);
            if (route.enemyDefeats)
            {
                if (hasDefeat || *route.enemyDefeats < 1 || !route.signal.empty())
                    throw std::invalid_argument("invalid defeat transition in " + id);
                hasDefeat = true;
            }
            else if (route.signal.empty() || !signals.insert(route.signal).second)
                throw std::invalid_argument("invalid signal transition in " + id + ": " + route.signal);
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
        validateStates(phase.spawners, SpawnerStates);
        validateStates(phase.npcs, NPCStates);
        std::set<std::string> speakers;
        for (const auto& talk : phase.events)
        {
            if (talk.target.empty() || talk.scenario.empty() || talk.playerRole.empty() || talk.prompt.empty()
                || !(talk.radius > 0) || !std::isfinite(talk.radius) || talk.target == talk.playerRole
                || !speakers.insert(talk.target).second)
            {
                throw std::invalid_argument("invalid Talk event in " + id);
            }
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

void PhaseDocument::ValidateReferences(const std::vector<std::string>& spawnerIds,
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
            if (!hasScenario(talk.scenario))
                throw std::invalid_argument(name + ": Unknown scenario: " + talk.scenario);
            if (!phase.Present(talk.target))
                throw std::invalid_argument(name + ": Talk requires Present NPC " + talk.target);
        }
    }
}

void PhaseController::Start(PhaseDocument document)
{
    document.Validate();
    mDocument = std::move(document);
    Transition(mDocument.initial);
}

void PhaseController::Transition(std::string next)
{
    if (!mCurrent.empty() && onTransition) onTransition();
    mCurrent = std::move(next);
    mDefeated = 0;
}

bool PhaseController::EmitSignal(const std::string& signal)
{
    if (mCurrent.empty())
    {
        return false;
    }
    const auto& routes = mDocument.phases.at(mCurrent).transitions;
    auto it = std::ranges::find(routes, signal, &PhaseTransition::signal);
    if (signal.empty() || it == routes.end())
    {
        return false;
    }
    Transition(it->next);
    return true;
}

void PhaseController::EnemyDefeated()
{
    if (!mCurrent.empty())
    {
        const auto& phase = mDocument.phases.at(mCurrent);
        for (const auto& route : phase.transitions)
        {
            if (route.enemyDefeats)
            {
                if (++mDefeated == *route.enemyDefeats) Transition(route.next);
                return;
            }
        }
    }
}
} // namespace toy::kit
