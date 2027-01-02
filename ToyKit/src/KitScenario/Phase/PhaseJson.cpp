#include "KitScenario/Phase/PhaseJson.h"
#include "../../KitEvent/EventFilterJson.h"
#include <algorithm>
#include "../../KitStudio/Document/JsonDocument.h"
#include "../../ProjectDefaultsCodec.h"
#include <limits>

namespace toy::kit {

namespace {
using Json = nlohmann::json;
using detail::CheckKeys;

constexpr std::array<std::string_view, 6> kComparisons{"Equal", "NotEqual", "AtLeast", "AtMost", "Set", "Unset"};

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
    if (!phase.contains(key))
    {
        return;
    }
    const auto& states = phase.at(key);
    if (!states.is_object())
    {
        throw std::invalid_argument(std::string("expected object: ") + key);
    }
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

PhaseDesc ReadPhases(const std::filesystem::path& file)
{
    return ParsePhases(ReadJsonSource(file));
}

std::optional<PhaseDesc> LoadPhases(const std::filesystem::path& file, std::optional<std::string>* source)
{
    if (file.empty() || !std::filesystem::exists(file))
    {
        if (source)
        {
            source->reset();
        }
        return std::nullopt;
    }
    if (!source)
    {
        return ReadPhases(file);
    }
    auto text = ReadJsonSource(file);
    auto phases = ParsePhases(text);
    *source = std::move(text);
    return phases;
}

std::string PhasesJson(const PhaseDesc& document)
{
    document.Validate();
    Json root{{"initial", document.initial}};
    for (const auto& [id, phase] : document.phases)
    {
        auto& value = root["phases"][id] = Json::object();
        value["type"] = kPhaseTypeNames.at(static_cast<size_t>(phase.type));
        if (const auto& time = phase.time)
        {
            value["time"] = {{"hour",time->hour},{"minute",time->minute},{"duration",time->duration}};
        }
        if (const auto& screen = phase.screen)
        {
            value["screen"] = {{"fadeOut", screen->fadeOut}, {"blackout", screen->blackout},
                {"fadeIn", screen->fadeIn}, {"hold", screen->hold}, {"title", screen->title},
                {"fontSize", screen->fontSize}, {"color", screen->color}};
        }
        if (phase.bgm)
        {
            value["bgm"] = detail::EncodeSceneAudio(*phase.bgm, true);
        }
        if (phase.weatherFadeSec > 0.f)
        {
            value["weatherFadeSec"] = phase.weatherFadeSec;
        }
        if (phase.weather)
        {
            value["weather"] = WeatherNames[static_cast<size_t>(*phase.weather)];
        }
        auto write = [&](const char* key, const auto& states, const auto& names) {
            for (const auto& [target, state] : states)
            {
                for (const auto& [name, candidate] : names)
                {
                    if (state == candidate)
                    {
                        value[key][target] = name;
                    }
                }
            }
        };
        write("spawners", phase.spawners, SpawnerStates);
        write("npcs", phase.npcs, NPCStates);
        if (!phase.interactions.empty())
        {
            value["interactions"] = phase.interactions;
        }
        for (const auto& trigger : phase.events)
        {
            if (trigger.startDelay)
            {
                value["events"].push_back({{"trigger","PhaseStart"}, {"scenario",trigger.scenario},
                                           {"delay",*trigger.startDelay}});
                continue;
            }
            value["events"].push_back({{"trigger","SceneSlot"}, {"event",trigger.signal},
                {"placementId",trigger.target}, {"action","StartScenario"},
                {"scenario",trigger.scenario}, {"playerRole",trigger.playerRole}});
        }
        for (const auto& route : phase.transitions)
        {
            Json item{{"next",route.next}};
            detail::WriteFilter(item, route.when);
            for (const auto& condition : route.conditions)
            {
                auto& list = item[route.matchAny ? "any" : "all"];
                if (condition.IsObjective())
                {
                    list.push_back({{"objective", condition.key},
                                    {"complete", condition.comparison == ProgressCondition::Comparison::Set}});
                    continue;
                }
                list.push_back({{"key", condition.key},
                                {"op", kComparisons.at(static_cast<size_t>(condition.comparison))},
                                {"value", condition.value}});
            }
            if (!route.afterCut.empty())
            {
                item["afterCut"] = route.afterCut;
            }
            if (!route.objective.empty())
            {
                item["objective"] = route.objective;
            }
            if (!route.spawner.empty())
            {
                item["spawner"] = route.spawner;
            }
            value["transitions"].push_back(std::move(item));
        }
    }
    return root.dump(2);
}

PhaseDesc ParsePhases(const std::string& json)
{
    const auto root = Json::parse(json);
    CheckKeys(root, {"initial", "phases"});
    PhaseDesc document;
    document.initial = Name(root, "initial");
    const auto& phases = root.at("phases");
    if (!phases.is_object())
    {
        throw std::invalid_argument("phases must be an object");
    }
    for (const auto& [id, value] : phases.items())
    {
        CheckKeys(value, {"type", "spawners", "npcs", "interactions", "events", "transitions", "time", "weather", "weatherFadeSec", "bgm", "screen"});
        const auto type = value.value("type", std::string{});
        const auto it = std::ranges::find(kPhaseTypeNames, type);
        if (it == kPhaseTypeNames.end())
        {
            throw std::invalid_argument("missing or invalid phase type: " + id);
        }
        auto& phase = document.phases[id];
        phase.type = static_cast<PhaseType>(it - kPhaseTypeNames.begin());
        if (value.contains("screen"))
        {
            const auto& data = value.at("screen");
            CheckKeys(data, {"fadeOut", "blackout", "fadeIn", "hold", "title", "fontSize", "color"});
            if ((data.contains("color") && (!data.at("color").is_array() || data.at("color").size() != 3)) ||
                (data.contains("fontSize") && !data.at("fontSize").is_number_integer()))
            {
                throw std::invalid_argument("Invalid screen style in " + id);
            }
            auto& screen = phase.screen.emplace();
            screen.fadeOut = data.value("fadeOut", 0.f);
            screen.blackout = data.value("blackout", 0.f);
            screen.fadeIn = data.value("fadeIn", 0.f);
            screen.hold = data.value("hold", 0.f);
            screen.title = data.value("title", "");
            screen.fontSize = data.value("fontSize", screen.fontSize);
            screen.color = data.value("color", screen.color);
        }
        if (value.contains("bgm"))
        {
            phase.bgm = detail::DecodeSceneAudio(value.at("bgm"));
        }
        if (value.contains("weatherFadeSec"))
        {
            const auto& seconds = value.at("weatherFadeSec");
            if (!seconds.is_number() || seconds < 0)
            {
                throw std::invalid_argument("invalid weather fade duration in " + id);
            }
            phase.weatherFadeSec = seconds.get<float>();
        }
        if (value.contains("weather"))
        {
            const auto name = Name(value, "weather");
            const auto it = std::ranges::find(WeatherNames, name);
            if (it == std::end(WeatherNames))
            {
                throw std::invalid_argument("invalid weather in " + id);
            }
            phase.weather = static_cast<WeatherType>(it - WeatherNames);
        }
        if (value.contains("time"))
        {
            const auto& time = value.at("time");
            CheckKeys(time, {"hour", "minute", "duration"});
            const auto hour = time.at("hour");
            const auto minute = time.value("minute", Json(0));
            if (!hour.is_number_integer() || hour < 0 || hour > 23 ||
                !minute.is_number_integer() || minute < 0 || minute > 59 ||
                (time.contains("duration") && !time.at("duration").is_number()))
            {
                throw std::invalid_argument("invalid phase time in " + id);
            }
            phase.time = PhaseTime{hour.get<int>(), minute.get<int>(), time.value("duration", 0.f)};
        }
        ReadStates(value, "spawners", phase.spawners, SpawnerStates);
        if (value.contains("interactions"))
        {
            value.at("interactions").get_to(phase.interactions);
        }
        ReadStates(value, "npcs", phase.npcs, NPCStates);
        for (const auto& event : List(value, "events"))
        {
            if (Name(event, "trigger") == "PhaseStart")
            {
                CheckKeys(event, {"trigger", "scenario", "delay"});
                PhaseScenario item;
                item.scenario = Name(event, "scenario");
                item.startDelay = event.value("delay", 0.f);
                phase.events.push_back(std::move(item));
                continue;
            }
            if (Name(event, "trigger") != "SceneSlot" || Name(event, "action") != "StartScenario")
            {
                throw std::invalid_argument("Unknown phase trigger or action in " + id);
            }
            CheckKeys(event, {"trigger", "event", "placementId", "action", "scenario", "playerRole"});
            phase.events.push_back({Name(event, "placementId"), Name(event, "scenario"),
                                    Name(event, "playerRole"), Name(event, "event")});
        }
        for (const auto& route : List(value, "transitions"))
        {
            const auto next = Name(route, "next");
            CheckKeys(route, {"event", "filter", "count", "next", "objective", "spawner", "afterCut", "all", "any"});
            phase.transitions.push_back({next, detail::ReadFilter(route),
                route.contains("objective") ? Name(route, "objective") : "",
                route.contains("spawner") ? Name(route, "spawner") : "",
                route.contains("afterCut") ? Name(route, "afterCut") : ""});
            auto& transition = phase.transitions.back();
            transition.matchAny = route.contains("any");
            if (route.contains("all") && (transition.matchAny || route.at("all").empty()))
            {
                throw std::invalid_argument("expected one nonempty condition group");
            }
            for (const auto& entry : List(route, transition.matchAny ? "any" : "all"))
            {
                if (entry.contains("objective"))
                {
                    CheckKeys(entry, {"objective", "complete"});
                    using Comparison = ProgressCondition::Comparison;
                    transition.conditions.push_back({Name(entry, "objective"),
                        entry.at("complete").get<bool>() ? Comparison::Set : Comparison::Unset,
                        0, ProgressCondition::Source::Objective});
                    continue;
                }
                CheckKeys(entry, {"key", "op", "value"});
                const auto op = std::ranges::find(kComparisons, Name(entry, "op"));
                const auto& value = entry.at("value");
                if (op == kComparisons.end() || !value.is_number_integer() ||
                    value.get<double>() < std::numeric_limits<int>::min() ||
                    value.get<double>() > std::numeric_limits<int>::max())
                {
                    throw std::invalid_argument("invalid progress comparison");
                }
                transition.conditions.push_back({Name(entry, "key"),
                    static_cast<ProgressCondition::Comparison>(op - kComparisons.begin()), value.get<int>()});
            }
        }
    }
    document.Validate();
    return document;
}

} // namespace toy::kit
