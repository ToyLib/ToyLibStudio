#include "KitEvent/EventDocument.h"
#include "KitScenario/ScenarioPlayer.h"
#include "Utils/Log.h"
#include "KitEvent/EventBus.h"
#include "KitEvent/StandardEvents.h"
#include "UI/MessageBoxActor.h"
#include "KitStudio/GearPaths.h"
#include "json.hpp"
#include "../KitEvent/EventFilterJson.h"
#include <cmath>
#include <algorithm>
#include <fstream>
#include <stdexcept>
#include <utility>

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
        if (item.contains("payload")) emission.payload = detail::ReadFields(item.at("payload"));
        if (item.contains("scope")) emission.scope = ParseEventScope(Required(item,"scope"));
    }
    else if (item.contains("payload") || item.contains("scope"))
        throw std::invalid_argument("Scenario payload or scope requires event");
    return route;
}
} // namespace

std::string ScenarioLine::Message() const
{
    return speaker.empty() ? text : speaker + "「" + text + "」";
}

static ScenarioDocument DecodeScenario(const std::string& json)
{
    const auto root = Json::parse(json);
    detail::CheckKeys(root, {"eventID", "start", "nodes"});
    ScenarioDocument result;
    result.eventID = Required(root, "eventID");
    result.start = Required(root, "start");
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
                throw std::invalid_argument("Invalid editorPos: " + id);
            line.editorPos = pos.get<std::array<float, 2>>();
        }
        line.speaker = item.value("speaker", "");
        line.text = Required(item, "text");
        if (item.contains("environment"))
        {
            detail::CheckKeys(item.at("environment"), {"id"});
            auto preset = Required(item.at("environment"), "id");
            if (!GearPaths::ValidId(preset))
            {
                throw std::runtime_error("Invalid environment ID: " + preset);
            }
            line.environment = std::move(preset);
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

ScenarioDesc ScenarioDocument::Build() const
{
    ScenarioDesc result{eventID, start, {}};
    for (const auto& node : nodes)
    {
        if (node.editorPos && (!std::isfinite((*node.editorPos)[0]) || !std::isfinite((*node.editorPos)[1])))
            throw std::invalid_argument("Invalid editorPos: " + node.id);
        if (!result.lines.emplace(node.id, node).second)
            throw std::runtime_error("Duplicate scenario node: " + node.id);
    }
    result.Validate();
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
    auto writeRoute = [](Json& item, const ScenarioRoute& route) {
        if (!route.next.empty()) item["next"] = route.next;
        if (route.emission)
        {
            const auto& emission = *route.emission;
            item["event"] = emission.event;
            if (!emission.payload.empty()) item["payload"] = detail::WriteFields(emission.payload);
            if (emission.scope) item["scope"] = ToString(*emission.scope);
        }
    };
    for (const auto& node : document.nodes)
    {
        Json item{{"id", node.id}, {"text", node.text}};
        if (!node.speaker.empty()) item["speaker"] = node.speaker;
        if (node.editorPos) item["editorPos"] = *node.editorPos;
        if (node.environment) item["environment"]["id"] = *node.environment;
        if (node.camera)
        {
            const auto& camera = *node.camera;
            Json look{{"actor", camera.actor}, {"offset", camera.offset}};
            if (!camera.marker.empty()) look["marker"] = camera.marker;
            item["camera"] = {{"position", camera.position}, {"lookAt", look}, {"duration", camera.duration}};
        }
        if (node.choices.empty()) writeRoute(item, node.routes.front());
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

int ScenarioDocument::Find(const std::string& id) const
{
    for (int i = 0; i < static_cast<int>(nodes.size()); ++i)
    {
        if (nodes[i].id == id)
        {
            return i;
        }
    }
    return -1;
}

int ScenarioDocument::Add()
{
    int n = 1;
    while (Find("node" + std::to_string(n)) >= 0)
    {
        ++n;
    }
    auto& node = nodes.emplace_back();
    node.id = "node" + std::to_string(n);
    node.routes.emplace_back();
    return static_cast<int>(nodes.size()) - 1;
}

void ScenarioDocument::Rename(int index, const std::string& id)
{
    auto& current = nodes.at(index).id;
    if (current == id)
    {
        return;
    }
    if (id.empty() || Find(id) >= 0)
    {
        throw std::runtime_error("Enter a unique, non-empty node ID.");
    }
    if (start == current)
    {
        start = id;
    }
    for (auto& node : nodes)
    {
        for (auto& route : node.routes)
            if (route.next == current) route.next = id;
    }
    current = id;
}

void ScenarioDocument::Remove(int index)
{
    const auto id = nodes.at(index).id;
    if (start == id)
    {
        throw std::runtime_error("Set another start node first.");
    }
    for (const auto& node : nodes)
    {
        if (node.id == id)
        {
            continue;
        }
        for (const auto& route : node.routes)
            if (route.next == id)
                throw std::runtime_error("Disconnect the link from " + node.id + " first.");
    }
    nodes.erase(nodes.begin() + index);
}

void ScenarioDocument::AddChoice(int index)
{
    auto& node = nodes.at(index);
    if (!node.choices.empty()) node.routes.emplace_back();
    node.choices.emplace_back();
}

void ScenarioDocument::MoveChoiceUp(int index, int choice)
{
    auto& node = nodes.at(index);
    auto& choices = node.choices;
    choices.at(choice).swap(choices.at(choice - 1));
    std::swap(node.routes.at(choice), node.routes.at(choice - 1));
    const int selected = node.defaultChoice;
    if (selected == choice)
    {
        node.defaultChoice = choice - 1;
    }
    else if (selected == choice - 1)
    {
        node.defaultChoice = choice;
    }
}

void ScenarioDocument::RemoveChoice(int index, int choice)
{
    auto& node = nodes.at(index);
    auto& choices = node.choices;
    if (choice < 0 || static_cast<size_t>(choice) >= choices.size())
        throw std::out_of_range("Invalid choice");
    choices.erase(choices.begin() + choice);
    if (!choices.empty()) node.routes.erase(node.routes.begin() + choice);
    if (node.defaultChoice == choice) node.defaultChoice = 0;
    else if (node.defaultChoice > choice) --node.defaultChoice;
}

void ScenarioDesc::Validate() const
{
    if (eventID.empty() || start.empty() || !lines.contains(start))
    {
        throw std::runtime_error("Invalid scenario eventID or start: " + eventID + " / " + start);
    }
    for (const auto& [id, line] : lines)
    {
        const size_t count = line.choices.empty() ? 1 : line.choices.size();
        if (id.empty() || line.text.empty() || line.routes.size() != count || line.defaultChoice < 0
            || static_cast<size_t>(line.defaultChoice) >= count)
        {
            throw std::runtime_error("Invalid scenario line or choices: " + id);
        }
        for (const auto& choice : line.choices)
        {
            if (choice.empty()) throw std::runtime_error("Empty choice: " + id);
        }
        if (line.environment && !GearPaths::ValidId(*line.environment))
        {
            throw std::runtime_error("Invalid environment ID: " + *line.environment);
        }
        if (line.camera)
        {
            const auto& camera = *line.camera;
            if (camera.position.empty() || camera.actor.empty() || !std::isfinite(camera.duration) || camera.duration < 0)
            {
                throw std::runtime_error("Invalid scenario camera: " + id);
            }
            for (float offset : camera.offset)
            {
                if (!std::isfinite(offset)) throw std::runtime_error("Invalid camera offset: " + id);
            }
        }
        for (const auto& route : line.routes)
        {
            if (route.emission)
            {
                const auto& emission = *route.emission;
                if (!EventDesc::ValidName(emission.event))
                    throw std::runtime_error("Invalid scenario event: " + emission.event);
                if (emission.scope)
                    EventRegistry::ValidateAddress(Event{.name=emission.event,.scope=*emission.scope});
            }
            if (!route.next.empty() && route.emission)
            {
                throw std::runtime_error("A scenario route cannot have both next and event");
            }
            if (!route.next.empty() && !lines.contains(route.next))
            {
                throw std::runtime_error("Unknown scenario destination: " + id + " -> " + route.next);
            }
        }
    }
}

ScenarioDesc LoadScenario(const std::filesystem::path& file)
{
    std::ifstream input(file, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot open scenario: " + file.string());
    }
    return ParseScenario(std::string(std::istreambuf_iterator<char>(input), {}));
}

namespace {
std::vector<ScenarioEntry> ReadDirectory(const std::filesystem::path& root,
                                         std::map<std::string, ScenarioDesc>* catalog)
{
    namespace fs = std::filesystem;
    std::vector<ScenarioEntry> entries;
    std::map<std::string, int> counts;
    if (!fs::exists(root))
    {
        return entries;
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
            auto scenario = LoadScenario(file.path());
            entry.id = scenario.eventID;
            if (catalog) catalog->emplace(entry.id, std::move(scenario));
            ++counts[entry.id];
        }
        catch (const std::exception& e)
        {
            entry.error = e.what();
        }
        entries.push_back(std::move(entry));
    }
    for (auto& entry : entries)
    {
        if (counts[entry.id] > 1)
        {
            entry.error = "Duplicate eventID";
            if (catalog) catalog->erase(entry.id);
        }
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
        return a.id == b.id ? a.file < b.file : a.id < b.id;
    });
    return entries;
}

} // namespace

std::vector<ScenarioEntry> ScanScenarios(const std::filesystem::path& directory)
{
    return ReadDirectory(directory, nullptr);
}

ScenarioDesc LoadScenario(const std::vector<ScenarioEntry>& entries, const std::string& id)
{
    const auto it = std::ranges::find(entries,id,&ScenarioEntry::id);
    if (it == entries.end()) throw std::invalid_argument("Unknown scenario: " + id);
    if (!it->error.empty()) throw std::invalid_argument(it->error);
    auto result = LoadScenario(it->file);
    if (result.eventID != id) throw std::invalid_argument("Scenario ID changed: " + id);
    return result;
}

void ScenarioCatalog::Load(const std::filesystem::path& assets)
{
    mEntries.clear();
    const auto root = GearPaths(assets).Resolve(GearPaths::Folder(GearPaths::Scenarios));
    for (const auto& entry : ReadDirectory(root, &mEntries))
        if (!entry.error.empty())
            toy::LogError("%s [%s]: %s", entry.file.string().c_str(), entry.id.c_str(), entry.error.c_str());
}

const ScenarioDesc& ScenarioCatalog::Get(const std::string& eventID) const
{
    auto it = mEntries.find(eventID);
    if (it == mEntries.end())
    {
        throw std::runtime_error("Unavailable scenario eventID: " + eventID);
    }
    return it->second;
}

void ScenarioPlayer::Play(EventBus& bus, toy::MessageBoxActor& box, ScenarioDesc scenario, OnEnd onEnd,
                          OnCamera onCamera, OnEnvironment onEnvironment)
{
    Play(bus, MessageBox(box), std::move(scenario), std::move(onEnd), std::move(onCamera), std::move(onEnvironment));
}

ScenarioPlayer::Present ScenarioPlayer::MessageBox(toy::MessageBoxActor& box)
{
    return [&box](const ScenarioLine& line, Decide decide) {
        if (line.choices.empty())
        {
            box.Show(line.Message(), [decide = std::move(decide)] { decide(0); });
        }
        else
        {
            box.ShowWithChoices(line.Message(), line.choices, std::move(decide), line.defaultChoice);
        }
    };
}

void ScenarioPlayer::Cancel()
{
    mPending.reset();
    mPresent = {};
    mOnEnd = {};
    mOnCamera = {};
    mOnEnvironment = {};
}

void ScenarioPlayer::Play(EventBus& bus, Present present, ScenarioDesc scenario, OnEnd onEnd,
                          OnCamera onCamera, OnEnvironment onEnvironment, Defer defer)
{
    scenario.Validate();
    ValidateEventReferences(bus.Registry(), scenario);
    Cancel();
    mPresent = std::move(present);
    mScenario = std::move(scenario);
    mOnEnd = [&bus, id = mScenario.eventID, done = std::move(onEnd), defer = std::move(defer)](const ScenarioRoute& route) {
        auto finish = [&bus, id, route, done] {
            bus.EmitSignal(Events::Scenario::Finished, {{"eventID", id}});
            if (route.emission) bus.EmitSignal(*route.emission);
            if (done) done();
        };
        if (defer) defer(std::move(finish));
        else finish();
    };
    mOnCamera = std::move(onCamera);
    mOnEnvironment = std::move(onEnvironment);
    bus.EmitSignal(Events::Scenario::Started, {{"eventID",mScenario.eventID}});
    Show(mScenario.start);
}

void ScenarioPlayer::Show(const std::string& id)
{
    // 行の表示前に環境と視点を切り替える。環境の切り替え失敗は記録し、会話は続行する。
    const auto& line = mScenario.lines.at(id);
    if (line.environment && mOnEnvironment && !mOnEnvironment(*line.environment))
    {
        toy::LogError("Scenario %s / %s: cannot switch environment to %s",
                      mScenario.eventID.c_str(), id.c_str(), line.environment->c_str());
    }
    if (line.camera && mOnCamera)
    {
        mOnCamera(*line.camera);
    }
    // Hide() も通常の決定通知を送る。中断・再生し直し・二重決定では行を進めない。
    mPending = std::make_shared<Decide>([this, &line](int index) {
        mPending.reset();
        Advance(line.routes.at(index));
    });
    mPresent(line, [pending = std::weak_ptr(mPending)](int index) {
        if (auto decide = pending.lock(); decide && *decide)
        {
            auto once = std::exchange(*decide, {});
            once(index);
        }
    });
}

void ScenarioPlayer::Advance(const ScenarioRoute& route)
{
    if (!route.next.empty())
    {
        Show(route.next);
        return;
    }
    mOnCamera = {};
    mOnEnvironment = {};
    // 終了通知から別の会話が始まっても、今回の終了処理がその状態を上書きしないようにする。
    auto done = std::move(mOnEnd);
    if (done)
    {
        done(route);
    }
}
} // namespace toy::kit
