#include "Utils/Log.h"
#include "KitScenario/ScenarioPlayer.h"
#include "UI/MessageBoxActor.h"
#include "KitStudio/GearPaths.h"
#include "json.hpp"
#include "../JsonKeys.h"
#include <cmath>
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
    if (item.contains("next") && item.contains("signal"))
    {
        throw std::runtime_error("A scenario route cannot have both next and signal");
    }
    ScenarioRoute route;
    if (item.contains("next"))
    {
        route.next = Required(item, "next");
    }
    if (item.contains("signal"))
    {
        route.signal = Required(item, "signal");
    }
    return route;
}
} // namespace

std::string ScenarioLine::Message() const
{
    return speaker.empty() ? text : speaker + "「" + text + "」";
}

ScenarioDesc ParseScenario(const std::string& json)
{
    const auto root = Json::parse(json);
    detail::CheckKeys(root, {"eventID", "start", "nodes"});
    ScenarioDesc result;
    result.eventID = Required(root, "eventID");
    result.start = Required(root, "start");
    for (const auto& item : root.at("nodes").get_ref<const Json::array_t&>())
    {
        // editorPos は Scenario Designer のノード配置で、ゲームでは使わない。
        detail::CheckKeys(item, {"id", "speaker", "text", "environment", "camera", "choices",
                                 "next", "signal", "defaultChoice", "editorPos"});
        const auto id = Required(item, "id");
        auto [it, inserted] = result.lines.try_emplace(id);
        if (!inserted)
        {
            throw std::runtime_error("Duplicate scenario node: " + id);
        }
        auto& line = it->second;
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
            if (choices.empty() || item.contains("next") || item.contains("signal"))
            {
                throw std::runtime_error("Invalid scenario choices: " + id);
            }
            for (const auto& choice : choices)
            {
                detail::CheckKeys(choice, {"text", "next", "signal"});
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
    result.Validate();
    return result;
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
            if (!route.next.empty() && !route.signal.empty())
            {
                throw std::runtime_error("A scenario route cannot have both next and signal");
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

void ScenarioCatalog::Load(const std::filesystem::path& assets)
{
    namespace fs = std::filesystem;
    mEntries.clear();
    std::map<std::string, fs::path> sources;
    for (const auto& file : fs::recursive_directory_iterator(GearPaths(assets).Resolve(GearPaths::Folder(GearPaths::Scenarios))))
    {
        if (!file.is_regular_file() || file.path().extension() != ".json")
        {
            continue;
        }
        try
        {
            auto scenario = LoadScenario(file.path());
            const auto [source, unique] = sources.emplace(scenario.eventID, file.path());
            if (!unique)
            {
                // 列挙順で別の会話が選ばれないよう、重複した ID は無効にする。
                mEntries.erase(scenario.eventID);
                toy::LogWarn("Duplicate scenario eventID %s: %s and %s",
                             scenario.eventID.c_str(), source->second.string().c_str(), file.path().string().c_str());
                continue;
            }
            mEntries.emplace(source->first, std::move(scenario));
        }
        catch (const std::exception& error)
        {
            toy::LogError("%s: %s", file.path().string().c_str(), error.what());
        }
    }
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

void ScenarioPlayer::Play(toy::MessageBoxActor& box, ScenarioDesc scenario, OnEnd onEnd,
                          OnCamera onCamera, OnEnvironment onEnvironment)
{
    Play(MessageBox(box), std::move(scenario), std::move(onEnd), std::move(onCamera), std::move(onEnvironment));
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

void ScenarioPlayer::Play(Present present, ScenarioDesc scenario, OnEnd onEnd,
                          OnCamera onCamera, OnEnvironment onEnvironment)
{
    Cancel();
    mPresent = std::move(present);
    mScenario = std::move(scenario);
    mOnEnd = std::move(onEnd);
    mOnCamera = std::move(onCamera);
    mOnEnvironment = std::move(onEnvironment);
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
    const auto signal = route.signal;
    if (done)
    {
        done(signal);
    }
}
} // namespace toy::kit
