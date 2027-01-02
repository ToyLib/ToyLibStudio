#include "KitScenario/ScenarioDocument.h"
#include "KitScenario/ScenarioJson.h"
#include "../KitEvent/EventFilterJson.h"
#include "KitCore/Project/DefinitionPaths.h"
#include <cmath>
#include "../KitStudio/Document/JsonDocument.h"
#include <algorithm>
#include <set>

namespace toy::kit {

namespace {
using Json = nlohmann::json;

std::string Required(const Json& item, const char* key)
{
    auto value = item.at(key).get<std::string>();
    if (value.empty())
    {
        throw std::runtime_error(std::string("Empty scenario field: ") + key);
    }
    return value;
}

void CheckVector(const Json& value, std::size_t size)
{
    if (!value.is_array() || value.size() != size)
    {
        throw std::invalid_argument("Invalid dialogue staging vector");
    }
}

ScenarioCamera ReadCamera(const Json& camera)
{
    detail::CheckKeys(camera, {"position", "lookAt", "duration"});
    ScenarioCamera result;
    result.position = Required(camera, "position");
    const auto& lookAt = camera.at("lookAt");
    detail::CheckKeys(lookAt, {"actor", "marker", "offset"});
    result.actor = Required(lookAt, "actor");
    auto number = [](const Json& value) {
        if (!value.is_number() || !std::isfinite(value.get<float>()))
        {
            throw std::invalid_argument("Camera values must be finite numbers");
        }
        return value.get<float>();
    };
    if (lookAt.contains("marker"))
    {
        result.marker = Required(lookAt, "marker");
    }
    if (lookAt.contains("offset"))
    {
        const auto& offset = lookAt.at("offset");
        if (!offset.is_array() || offset.size() != 3)
        {
            throw std::invalid_argument("Camera offset must be [x,y,z]");
        }
        for (size_t i = 0; i < 3; ++i)
        {
            result.offset[i] = number(offset[i]);
        }
    }
    if (camera.contains("duration"))
    {
        result.duration = number(camera.at("duration"));
    }
    if (result.duration < 0.f)
    {
        throw std::invalid_argument("Negative camera duration");
    }
    return result;
}

ScenarioRoute Route(const Json& item)
{
    if (item.contains("next") && item.contains("event"))
    {
        throw std::runtime_error("A scenario route cannot have both next and event");
    }
    ScenarioRoute route;
    if (item.contains("next"))
    {
        route.next = Required(item, "next");
    }
    if (item.contains("event"))
    {
        auto& emission = route.emission.emplace();
        emission.event = Required(item, "event");
        if (item.contains("payload"))
        {
            emission.payload = detail::ReadFields(item.at("payload"));
        }
        if (item.contains("scope"))
        {
            emission.scope = ParseEventScope(Required(item,"scope"));
        }
    }
    else if (item.contains("payload") || item.contains("scope"))
    {
        throw std::invalid_argument("Scenario payload or scope requires event");
    }
    return route;
}
} // namespace

static ScenarioDocument DecodeScenario(const std::string& json)
{
    const auto root = Json::parse(json);
    detail::CheckKeys(root, {"eventID", "start", "nodes", "staging"});
    ScenarioDocument result;
    result.eventID = Required(root, "eventID");
    result.start = Required(root, "start");
    if (root.contains("staging"))
    {
        const auto& data = root.at("staging");
        detail::CheckKeys(data, {"shot", "firstXZ", "secondXZ", "secondScale", "light", "sound",
                                 "particles", "message", "returnView", "motion", "glow"});
        auto& stage = result.staging.emplace();
        if (data.contains("firstXZ"))
        {
            CheckVector(data.at("firstXZ"), 2);
            data.at("firstXZ").get_to(stage.firstXZ.emplace());
        }
        if (data.contains("secondXZ"))
        {
            CheckVector(data.at("secondXZ"), 2);
            data.at("secondXZ").get_to(stage.secondXZ.emplace());
        }
        if (data.contains("secondScale"))
        {
            data.at("secondScale").get_to(stage.secondScale.emplace());
        }
        {
            const auto& item = data.at("shot");
            detail::CheckKeys(item, {"sideDistance", "towardFirst", "eyeHeight", "targetHeight", "duration"});
            auto& value = stage.shot;
            item.at("sideDistance").get_to(value.sideDistance);
            item.at("towardFirst").get_to(value.towardFirst);
            item.at("eyeHeight").get_to(value.eyeHeight);
            item.at("targetHeight").get_to(value.targetHeight);
            item.at("duration").get_to(value.duration);
        }
        if (data.contains("light"))
        {
            const auto& item = data.at("light");
            detail::CheckKeys(item, {"color", "intensity"});
            CheckVector(item.at("color"), 3);
            auto& value = stage.light.emplace();
            item.at("color").get_to(value.color);
            item.at("intensity").get_to(value.intensity);
        }
        if (data.contains("sound"))
        {
            const auto& item = data.at("sound");
            detail::CheckKeys(item, {"path", "volume"});
            auto& value = stage.sound.emplace();
            item.at("path").get_to(value.path);
            item.at("volume").get_to(value.volume);
        }
        if (data.contains("particles"))
        {
            const auto& item = data.at("particles");
            detail::CheckKeys(item, {"intro", "start", "end", "height"});
            auto& value = stage.particles.emplace();
            item.at("intro").get_to(value.intro);
            item.at("start").get_to(value.start);
            item.at("end").get_to(value.end);
            item.at("height").get_to(value.height);
        }
        if (data.contains("message"))
        {
            const auto& item = data.at("message");
            detail::CheckKeys(item, {"text", "seconds"});
            auto& value = stage.message.emplace();
            item.at("text").get_to(value.text);
            item.at("seconds").get_to(value.seconds);
        }
        if (data.contains("returnView"))
        {
            const auto& item = data.at("returnView");
            detail::CheckKeys(item, {"eye", "target"});
            auto& value = stage.returnView.emplace();
            item.at("eye").get_to(value.eye);
            item.at("target").get_to(value.target);
        }
        if (data.contains("motion"))
        {
            const auto& item = data.at("motion");
            detail::CheckKeys(item, {"delay", "duration"});
            auto& value = stage.motion.emplace();
            item.at("delay").get_to(value.delay);
            item.at("duration").get_to(value.duration);
        }
        if (data.contains("glow"))
        {
            const auto& item = data.at("glow");
            detail::CheckKeys(item, {"colors", "pulseSpeed", "spacing", "height", "rise", "stagger", "seconds", "beamDelay", "intensity", "pulseIntensity"});
            CheckVector(item.at("colors"), 3);
            for (const auto& color : item.at("colors"))
            {
                CheckVector(color, 3);
            }
            auto& value = stage.glow.emplace();
            item.at("colors").get_to(value.colors);
            item.at("pulseSpeed").get_to(value.pulseSpeed);
            item.at("spacing").get_to(value.spacing);
            item.at("height").get_to(value.height);
            item.at("rise").get_to(value.rise);
            item.at("stagger").get_to(value.stagger);
            item.at("seconds").get_to(value.seconds);
            item.at("beamDelay").get_to(value.beamDelay);
            item.at("intensity").get_to(value.intensity);
            item.at("pulseIntensity").get_to(value.pulseIntensity);
        }
    }
    for (const auto& item : root.at("nodes").get_ref<const Json::array_t&>())
    {
        // editorPos は Game Flow Designer のノード配置で、ゲームでは使わない。
        detail::CheckKeys(item, {"id", "speaker", "text", "environment", "camera", "choices",
                                 "next", "event", "payload", "scope", "defaultChoice", "editorPos"});
        const auto id = Required(item, "id");
        auto& line = result.nodes.emplace_back();
        line.id = id;
        if (item.contains("editorPos"))
        {
            const auto& pos = item.at("editorPos");
            if (!pos.is_array() || pos.size() != 2 || !pos[0].is_number() || !pos[1].is_number())
            {
                throw std::invalid_argument("Invalid editorPos: " + id);
            }
            line.editorPos = pos.get<std::array<float, 2>>();
        }
        line.speaker = item.value("speaker", "");
        line.text = Required(item, "text");
        if (item.contains("environment"))
        {
            detail::CheckKeys(item.at("environment"), {"id", "duration"});
            auto preset = Required(item.at("environment"), "id");
            if (!DefinitionPaths::ValidId(preset))
            {
                throw std::runtime_error("Invalid environment ID: " + preset);
            }
            line.environment = std::move(preset);
            line.environmentDuration = item.at("environment").value("duration", 0.f);
        }
        if (item.contains("camera"))
        {
            line.camera = ReadCamera(item.at("camera"));
        }
        if (item.contains("choices"))
        {
            const auto& choices = item.at("choices").get_ref<const Json::array_t&>();
            if (choices.empty() || item.contains("next") || item.contains("event") || item.contains("payload") || item.contains("scope"))
            {
                throw std::runtime_error("Invalid scenario choices: " + id);
            }
            for (const auto& choice : choices)
            {
                detail::CheckKeys(choice, {"text", "next", "event", "payload", "scope"});
                line.choices.push_back(Required(choice, "text"));
                line.routes.push_back(Route(choice));
            }
        }
        else
        {
            line.routes.push_back(Route(item));
        }
        if (item.contains("defaultChoice"))
        {
            const auto& index = item.at("defaultChoice");
            if (!index.is_number_integer() || index < 0 || index >= line.choices.size())
            {
                throw std::runtime_error("Invalid scenario defaultChoice: " + id);
            }
            line.defaultChoice = index.get<int>();
        }
    }
    return result;
}

ScenarioDesc ParseScenario(const std::string& json)
{
    return DecodeScenario(json).Build();
}

ScenarioDocument ParseScenarioDocument(const std::string& json)
{
    auto document = DecodeScenario(json);
    document.Build();
    return document;
}

std::string ScenarioJson(const ScenarioDocument& document)
{
    document.Build();
    Json root{{"eventID", document.eventID}, {"start", document.start}};
    if (document.staging)
    {
        const auto& stage = *document.staging;
        auto& data = root["staging"];
        if (stage.firstXZ)
        {
            data["firstXZ"] = *stage.firstXZ;
        }
        if (stage.secondXZ)
        {
            data["secondXZ"] = *stage.secondXZ;
        }
        if (stage.secondScale)
        {
            data["secondScale"] = *stage.secondScale;
        }
        {
            const auto& value = stage.shot;
            auto& item = data["shot"];
            item["sideDistance"] = value.sideDistance;
            item["towardFirst"] = value.towardFirst;
            item["eyeHeight"] = value.eyeHeight;
            item["targetHeight"] = value.targetHeight;
            item["duration"] = value.duration;
        }
        if (stage.light)
        {
            const auto& value = *stage.light;
            auto& item = data["light"];
            item["color"] = value.color;
            item["intensity"] = value.intensity;
        }
        if (stage.sound)
        {
            const auto& value = *stage.sound;
            auto& item = data["sound"];
            item["path"] = value.path;
            item["volume"] = value.volume;
        }
        if (stage.particles)
        {
            const auto& value = *stage.particles;
            auto& item = data["particles"];
            item["intro"] = value.intro;
            item["start"] = value.start;
            item["end"] = value.end;
            item["height"] = value.height;
        }
        if (stage.message)
        {
            const auto& value = *stage.message;
            auto& item = data["message"];
            item["text"] = value.text;
            item["seconds"] = value.seconds;
        }
        if (stage.returnView)
        {
            const auto& value = *stage.returnView;
            auto& item = data["returnView"];
            item["eye"] = value.eye;
            item["target"] = value.target;
        }
        if (stage.motion)
        {
            const auto& value = *stage.motion;
            auto& item = data["motion"];
            item["delay"] = value.delay;
            item["duration"] = value.duration;
        }
        if (stage.glow)
        {
            const auto& value = *stage.glow;
            auto& item = data["glow"];
            item["colors"] = value.colors;
            item["pulseSpeed"] = value.pulseSpeed;
            item["spacing"] = value.spacing;
            item["height"] = value.height;
            item["rise"] = value.rise;
            item["stagger"] = value.stagger;
            item["seconds"] = value.seconds;
            item["beamDelay"] = value.beamDelay;
            item["intensity"] = value.intensity;
            item["pulseIntensity"] = value.pulseIntensity;
        }
    }
    auto writeRoute = [](Json& item, const ScenarioRoute& route) {
        if (!route.next.empty())
        {
            item["next"] = route.next;
        }
        if (route.emission)
        {
            const auto& emission = *route.emission;
            item["event"] = emission.event;
            if (!emission.payload.empty())
            {
                item["payload"] = detail::WriteFields(emission.payload);
            }
            if (emission.scope)
            {
                item["scope"] = ToString(*emission.scope);
            }
        }
    };
    for (const auto& node : document.nodes)
    {
        Json item{{"id", node.id}, {"text", node.text}};
        if (!node.speaker.empty())
        {
            item["speaker"] = node.speaker;
        }
        if (node.editorPos)
        {
            item["editorPos"] = *node.editorPos;
        }
        if (node.environment)
        {
            item["environment"]["id"] = *node.environment;
            if (node.environmentDuration > 0.f)
            {
                item["environment"]["duration"] = node.environmentDuration;
            }
        }
        if (node.camera)
        {
            const auto& camera = *node.camera;
            Json look{{"actor", camera.actor}, {"offset", camera.offset}};
            if (!camera.marker.empty())
            {
                look["marker"] = camera.marker;
            }
            item["camera"] = {{"position", camera.position}, {"lookAt", look}, {"duration", camera.duration}};
        }
        if (node.choices.empty())
        {
            writeRoute(item, node.routes.front());
        }
        else
        {
            item["defaultChoice"] = node.defaultChoice;
            for (size_t i = 0; i < node.choices.size(); ++i)
            {
                Json choice{{"text", node.choices[i]}};
                writeRoute(choice, node.routes[i]);
                item["choices"].push_back(std::move(choice));
            }
        }
        root["nodes"].push_back(std::move(item));
    }
    return root.dump(2);
}

ScenarioDocument ReadScenarioDocument(const std::filesystem::path& file, std::optional<std::string>& source)
{
    auto text = ReadJsonSource(file);
    auto document = ParseScenarioDocument(text);
    source = std::move(text);
    return document;
}

ScenarioDesc LoadScenario(const std::filesystem::path& file)
{
    return ParseScenario(ReadJsonSource(file));
}

ResolvedScenarios ReadScenarios(const DefinitionPaths& paths)
{
    const auto root = paths.SourceDirectory(DefinitionPaths::Scenarios);
    namespace fs = std::filesystem;
    ResolvedScenarios result;
    auto& entries = result.files;
    std::set<std::string> duplicates;
    if (!fs::exists(root))
    {
        return result;
    }
    for (const auto& file : fs::recursive_directory_iterator(root))
    {
        if (!file.is_regular_file() || file.path().extension() != ".json")
        {
            continue;
        }
        ScenarioEntry entry{file.path(), {}, {}};
        try
        {
            paths.RequireJsonFile(DefinitionPaths::Scenarios, file.path());
            auto scenario = LoadScenario(file.path());
            entry.id = scenario.eventID;
            if (!result.definitions.try_emplace(entry.id, std::move(scenario)).second)
            {
                duplicates.insert(entry.id);
            }
        }
        catch (const std::exception& e)
        {
            entry.error = e.what();
        }
        entries.push_back(std::move(entry));
    }
    // 走査順によって採用されるファイルが変わらないよう、重複した全件を除外する。
    for (const auto& id : duplicates)
    {
        result.definitions.erase(id);
    }
    for (auto& entry : entries)
    {
        if (duplicates.contains(entry.id))
        {
            entry.error = "Duplicate eventID";
        }
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
        return a.id == b.id ? a.file < b.file : a.id < b.id;
    });
    return result;
}

} // namespace toy::kit
