#include "KitPhase/PhaseController.h"
#include "../JsonKeys.h"
#include <cmath>
#include <fstream>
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

std::vector<PhaseAction> Actions(const Json& items, PhaseDocument& document)
{
    using Kind = PhaseAction::Kind;
    std::vector<PhaseAction> actions;
    for (const auto& item : items)
    {
        const auto type = Name(item, "type");
        if (type == "SpawnNPC")
        {
            CheckKeys(item, {"type", "target"});
            auto target = Name(item, "target");
            document.deferredNPCs.insert(target);
            actions.push_back({Kind::SpawnNPC, target});
        }
        else if (type == "StopSpawner" || type == "StartSpawner")
        {
            CheckKeys(item, {"type"});
            actions.push_back({type == "StopSpawner" ? Kind::StopSpawner : Kind::StartSpawner, {}});
        }
        else
        {
            throw std::invalid_argument("unknown action: " + type);
        }
    }
    return actions;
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

PhaseDocument ParsePhases(const std::string& json)
{
    const auto root = Json::parse(json);
    CheckKeys(root, {"initial", "phases"});
    PhaseDocument document;
    document.initial = Name(root, "initial");
    const auto& phases = root.at("phases");
    if (!phases.is_object() || !phases.contains(document.initial))
    {
        throw std::invalid_argument("invalid initial phase: " + document.initial);
    }
    for (const auto& [id, value] : phases.items())
    {
        if (id.empty())
        {
            throw std::invalid_argument("empty phase ID");
        }
        CheckKeys(value, {"onEnter", "onExit", "events", "transitions"});
        auto& phase = document.phases[id];
        phase.onEnter = Actions(List(value, "onEnter"), document);
        phase.onExit = Actions(List(value, "onExit"), document);
        std::set<std::string> speakers;
        for (const auto& event : List(value, "events"))
        {
            CheckKeys(event, {"trigger", "target", "scenario", "playerRole", "radius", "prompt", "requireGrounded"});
            PhaseTalk talk{Name(event, "target"), Name(event, "scenario"), Name(event, "playerRole"),
                           Name(event, "prompt"), event.value("radius", 2.f), event.value("requireGrounded", false)};
            if (Name(event, "trigger") != "Talk" || !(talk.radius > 0) || !std::isfinite(talk.radius)
                || talk.target == talk.playerRole || !speakers.insert(talk.target).second)
            {
                throw std::invalid_argument("invalid Talk event in " + id);
            }
            phase.events.push_back(std::move(talk));
        }
        for (const auto& route : List(value, "transitions"))
        {
            const auto next = Name(route, "next");
            if (!phases.contains(next))
            {
                throw std::invalid_argument("unknown phase: " + next);
            }
            if (route.contains("signal"))
            {
                CheckKeys(route, {"signal", "next"});
                if (!phase.signals.emplace(Name(route, "signal"), next).second)
                {
                    throw std::invalid_argument("duplicate signal in " + id);
                }
            }
            else
            {
                CheckKeys(route, {"enemyDefeats", "next"});
                const auto& count = route.at("enemyDefeats");
                if (!count.is_number_integer() || count < 1 || count > std::numeric_limits<int>::max() || phase.defeatCount)
                {
                    throw std::invalid_argument("invalid or duplicate enemyDefeats in " + id);
                }
                phase.defeatCount = count.get<int>();
                phase.defeatTarget = next;
            }
        }
    }
    return document;
}

void PhaseController::Start(PhaseDocument document, Execute execute)
{
    mDocument = std::move(document);
    mExecute = std::move(execute);
    mCurrent.clear();
    Transition(mDocument.initial);
}

void PhaseController::Transition(std::string next)
{
    mTransitioning = true;
    if (!mCurrent.empty())
    {
        for (const auto& action : mDocument.phases.at(mCurrent).onExit)
        {
            mExecute(action);
        }
    }
    mCurrent = std::move(next);
    mDefeated = 0;
    for (const auto& action : mDocument.phases.at(mCurrent).onEnter)
    {
        mExecute(action);
    }
    mTransitioning = false;
}

bool PhaseController::EmitSignal(const std::string& signal)
{
    if (mCurrent.empty() || mTransitioning)
    {
        return false;
    }
    const auto& routes = mDocument.phases.at(mCurrent).signals;
    auto it = routes.find(signal);
    if (it == routes.end())
    {
        return false;
    }
    Transition(it->second);
    return true;
}

void PhaseController::EnemyDefeated()
{
    if (!mCurrent.empty() && !mTransitioning)
    {
        const auto& phase = mDocument.phases.at(mCurrent);
        if (phase.defeatCount && ++mDefeated == phase.defeatCount)
        {
            Transition(phase.defeatTarget);
        }
    }
}
} // namespace toy::kit
