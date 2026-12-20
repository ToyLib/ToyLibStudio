#include "TestSupport.h"
#include "ScenarioDesigner/Document.h"
#include "../../ToyKit/src/KitScene/EnvironmentJson.h"
#include "KitStudio/StudioPaths.h"
#include "KitScene/IScene.h"
#include <fstream>
#include <filesystem>
#include "Utils/JsonHelper.h"

namespace tests {
namespace {
using namespace toy::kit;

void SceneAudioFiles()
{
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / ("SceneAudio_" + std::to_string(SDL_GetTicksNS()));
    const auto file = dir / "Audio.json";
    SceneAudio audio;
    audio.Init(nullptr, file.string());
    CHECK(audio.Settings().mode == BGMMode::Continue);
    SceneAudioSettings play{BGMMode::Play, "Studio/BGM/Music.ogg", .5f, 1.f};
    CHECK(audio.Save(play));
    CHECK(!SceneAudio::SaveAs(file.string(), play));
    SceneAudio other;
    other.Init(nullptr, file.string());
    CHECK(other.Settings() == play);
    CHECK(!audio.Save({BGMMode::Play, ""}));
    CHECK(!audio.Save({BGMMode::Play, "Studio/BGM/../other.ogg"}));
    CHECK(!audio.Save({BGMMode::Play, play.file, 2}));
    CHECK(!audio.Save({BGMMode::Play, play.file, 1, -1}));
    CHECK(audio.Save({BGMMode::Stop}));
    CHECK(!other.Save(play));
    CHECK(other.Reload() && other.Settings().mode == BGMMode::Stop);
    CHECK(audio.Save({BGMMode::Continue}));
    CHECK(other.Reload() && other.Settings().mode == BGMMode::Continue);
    std::ofstream(file) << R"({"bgm":{"mode":"Stop"}})";
    CHECK(!other.Reload() && other.Settings() == SceneAudioSettings{});
    std::ofstream(file) << R"({"bgm":{"mode":"Unknown"}})";
    CHECK(!other.Reload() && other.Settings().mode == BGMMode::Continue);
    CHECK(!other.Save(play));
    fs::remove_all(dir);
}

void EnvironmentPresets()
{
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("PresetTest_" + std::to_string(SDL_GetTicksNS()));
    const auto scenes = root / "Studio/Scenes";
    const auto dir = scenes / "Field/Environments";
    fs::create_directories(dir);
    fs::create_directories(scenes / "Snow/Environments");
    const auto data = detail::EncodeEnvironment(EnvironmentDesc{});
    for (auto file : {"Sunset.json", "Night.json", "Night.json.bak01", "Default.json", "bad name.json"})
    {
        std::ofstream(dir / file) << data;
    }
    std::ofstream(scenes / "Snow/Environments/Storm.json") << data;
    const std::vector<std::string> field{"Default", "Night", "Sunset"};
    CHECK(SceneEnvironment::ListPresets(root.string(), "Field") == field);
    const std::vector<std::string> snow{"Default", "Storm"};
    CHECK(SceneEnvironment::ListPresets(root.string(), "Snow") == snow);
    CHECK(SceneEnvironment::ListPresets(root.string(), "Title") == std::vector<std::string>{"Default"});
    CHECK(SceneEnvironment::ListPresets(root.string(), "../Field").empty());
    std::ofstream(scenes / "Snow/Environments/Night.json") << data;
    const auto choices = scenario_designer::ScanEnvironments(root);
    CHECK(choices.size() == 3);
    const std::vector<std::string> shared{"Field", "Snow"};
    CHECK(choices.at("Night") == shared && choices.at("Storm").front() == "Snow");

    scenario_designer::Document draft;
    draft.New(root / "Studio/Scenarios", "Dusk");
    auto& node = draft.data["nodes"][0];
    node["text"] = "Good evening";
    node["environment"]["id"] = "Night";
    draft.Save();
    CHECK(LoadScenario(draft.file).lines.at("start").environment == "Night");
    node["environment"]["id"] = "Default";
    draft.Save();
    CHECK(LoadScenario(draft.file).lines.at("start").environment == "Default");
    node.erase("environment");
    draft.Save();
    CHECK(!LoadScenario(draft.file).lines.at("start").environment);
    fs::remove_all(root);
}

void EnvironmentFog()
{
    using toy::kit::detail::DecodeEnvironment;
    using toy::kit::detail::EncodeEnvironment;
    using toy::WeatherType;
    EnvironmentDesc d;
    d.sun.Position = Vector3::UnitY;
    d.sun.Target = Vector3::Zero;
    d.fog.MinDist = 2.f;
    d.fog.MaxDist = 200.f;
    auto old = EncodeEnvironment(d);
    old["fog"].erase("distanceScale");
    old["fog"].erase("weatherEnabled");
    d = DecodeEnvironment(old);
    CHECK(d.fogDistanceScale == 1.f && !d.weatherFogEnabled);
    CHECK(d.FogFar(WeatherType::STORM) == 200.f);
    d.fogDistanceScale = 2.f;
    CHECK(d.FogFar(WeatherType::RAIN) == 400.f);
    d.weatherFogEnabled = true;
    const auto copy = DecodeEnvironment(EncodeEnvironment(d));
    CHECK(copy.fog.MinDist == 2.f && copy.fog.MaxDist == 200.f);
    CHECK(copy.weatherFogEnabled && copy.fogDistanceScale == 2.f);
    const float distances[] = {480, 400, 320, 240, 120, 160};
    for (int i = 0; i < 6; ++i)
    {
        CHECK(std::abs(copy.FogFar(static_cast<WeatherType>(i)) - distances[i]) < .001f);
    }
    for (auto sky : {SkyType::None, SkyType::Space})
    {
        d.sky = sky;
        CHECK(d.FogFar(WeatherType::STORM) == 400.f);
    }
    d.sky = SkyType::Weather;
    d.fog.MinDist = 150.f;
    CHECK(d.FogFar(WeatherType::STORM) > d.fog.MinDist && d.fog.MaxDist == 200.f);
    for (auto invalid : {nlohmann::json{{"distanceScale", 0}},
                         nlohmann::json{{"distanceScale", 5.1}},
                         nlohmann::json{{"weatherEnabled", 1}}})
    {
        auto bad = old;
        bad["fog"].update(invalid);
        bool rejected = false;
        try
        {
            DecodeEnvironment(bad);
        }
        catch (const std::invalid_argument&)
        {
            rejected = true;
        }
        CHECK(rejected);
    }
}

void CodeEnvironmentValidation()
{
    auto rejects = [](EnvironmentDesc settings) {
        try
        {
            toy::kit::detail::ValidateEnvironment(settings);
        }
        catch (const std::invalid_argument&)
        {
            return true;
        }
        return false;
    };
    CHECK(!rejects({}));
    CHECK(rejects({.hour = 24}));
    CHECK(rejects({.weatherIntensity = 1.1f}));
    CHECK(rejects({.fogDistanceScale = 5.1f}));
    EnvironmentDesc invalid;
    invalid.sun.Position = invalid.sun.Target;
    CHECK(rejects(invalid));
}

void EnvironmentSkies()
{
    using toy::kit::detail::EncodeEnvironment;
    using toy::kit::detail::DecodeEnvironment;
    EnvironmentDesc d;
    d.sun.Position = Vector3::UnitY;
    d.sun.Target = Vector3::Zero;
    d.fog.MinDist = 1;
    d.fog.MaxDist = 100;
    auto root = EncodeEnvironment(d);
    root.erase("sky");
    root["lighting"].erase("automatic");
    root["weather"].erase("intensity");
    root["time"].erase("restoreOnExit");
    CHECK(DecodeEnvironment(root).automaticLighting);
    CHECK(DecodeEnvironment(root).sky == SkyType::Weather);
    root["weather"]["dome"] = false;
    const auto noDome = DecodeEnvironment(root);
    CHECK(noDome.sky == SkyType::None && !noDome.automaticLighting);
    EnvironmentDesc code;
    code.sky = SkyType::None;
    CHECK(code.automaticLighting);
    auto manual = root;
    manual["lighting"]["automatic"] = true;
    CHECK(DecodeEnvironment(manual).automaticLighting);

    root["sky"] = {{"type", "Space"}, {"rotationSpeed", -0.25}};
    d = DecodeEnvironment(root);
    CHECK(d.sky == SkyType::Space && d.space.rotationSpeed == -0.25f);
    CHECK(d.space.starDensity == toy::SpaceDomeSettings{}.starDensity);
    CHECK(!d.automaticLighting && !d.restoreTime && d.weatherIntensity == 1.f);
    d.automaticLighting = true;
    d.restoreTime = true;
    d.weatherIntensity = .25f;
    d.space.starDensity = 0.4f;
    d.space.starBrightness = 1.5f;
    d.space.nebulaStrength = 0.8f;
    d.weather = toy::WeatherType::SNOW;
    auto saved = EncodeEnvironment(d);
    CHECK(saved["weather"]["dome"] == false);
    CHECK(!saved.contains("bgm"));
    CHECK(!saved.contains("nameBoard"));
    CHECK(!saved.contains("postEffect"));
    const auto copy = DecodeEnvironment(saved);
    CHECK(copy.automaticLighting && copy.restoreTime && copy.weatherIntensity == .25f);
    for (float intensity : {-.1f, 1.1f})
    {
        auto bad = saved;
        bad["weather"]["intensity"] = intensity;
        bool rejected = false;
        try
        {
            DecodeEnvironment(bad);
        }
        catch (const std::invalid_argument&)
        {
            rejected = true;
        }
        CHECK(rejected);
    }
    CHECK(copy.sky == SkyType::Space && copy.weather == toy::WeatherType::SNOW);
    CHECK(copy.space.starDensity == 0.4f && copy.space.starBrightness == 1.5f);
    CHECK(copy.space.nebulaStrength == 0.8f && copy.space.rotationSpeed == -0.25f);
    for (const auto& invalid : {nlohmann::json{{"type", "Unknown"}},
                                nlohmann::json{{"type", "Space"}, {"starDensity", 2}}})
    {
        saved["sky"] = invalid;
        bool rejected = false;
        try
        {
            DecodeEnvironment(saved);
        }
        catch (const std::invalid_argument&)
        {
            rejected = true;
        }
        CHECK(rejected);
    }
}
} // namespace

void RunEnvironmentTests()
{
    SceneAudioFiles();
    EnvironmentPresets();
    EnvironmentSkies();
    CodeEnvironmentValidation();
    EnvironmentFog();
}
} // namespace tests
