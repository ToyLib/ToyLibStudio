#include "KitScene/Environment/EnvironmentDocument.h"
#include "KitScene/SceneEditingSession.h"
#include "KitScene/Audio/SceneAudioDocument.h"
#include "KitScenario/ScenarioJson.h"
#include "KitGameplay/Spawn/SpawnDifficultyJson.h"
#include "TestSupport.h"
#include "FlowDesigner/Document.h"
#include "../../ToyKit/src/KitScene/Environment/EnvironmentJson.h"
#include "../../Game/ProjectData.h"
#include "KitScene/IScene.h"
#include "KitUI/HUD/HudJson.h"
#include "../../ToyKitGear/src/GearEditor/Layout/LayoutDraft.h"
#include <fstream>
#include <filesystem>
#include "Utils/JsonHelper.h"

namespace tests {
namespace {
using namespace toy::kit;

// 同梱作品とテンプレートの実ファイルを変更せず、保存形式と再編集後の定義を比較する。
void ProjectSceneRoundTrips()
{
    namespace fs = std::filesystem;
    const auto root = fs::path(__FILE__).parent_path().parent_path().parent_path();
    for (const auto& project : {root / "Game/OniTaiji", root / "Game/StarRelayGear", root / "ToyKit/Templates/Starter"})
    {
        const auto studio = project / "KitGear";
        for (const auto& file : fs::recursive_directory_iterator(studio / "Scenes"))
        {
            const auto& path = file.path();
            if (path.extension() != ".json")
            {
                continue;
            }
            std::ifstream input(path);
            const std::string text(std::istreambuf_iterator<char>(input), {});
            if (path.filename() == "Layout.json")
            {
                const auto document = LoadSceneLayout(path.string());
                CHECK(document);
                const auto encoded = SceneLayoutJson(document->desc);
                CHECK(SceneLayoutJson(ParseSceneLayout(encoded)) == encoded);
                const gear::LayoutDraft draft(*document);
                CHECK(draft.desc == document->desc);
                CHECK(ParseSceneLayout(SceneLayoutJson(draft.desc)) == draft.desc);
            }
            else if (path.filename() == "Environment.json" || path.parent_path().filename() == "Environments")
            {
                const auto environment = ParseEnvironment(text);
                const auto encoded = EnvironmentJson(environment);
                CHECK(ParseEnvironment(encoded) == environment);
                CHECK(EnvironmentJson(ParseEnvironment(encoded)) == encoded);
            }
            else if (path.filename() == "Audio.json")
            {
                const auto audio = ParseSceneAudio(text);
                CHECK(ParseSceneAudio(SceneAudioJson(audio)) == audio);
            }
            else if (path.filename() == "HUD.json")
            {
                const auto scene = path.parent_path().filename().string();
                CHECK(!LoadSceneHud(game_entry::ProjectData(project), scene).id.empty());
            }
        }
        if (fs::exists(studio / "HUDs"))
        {
            for (const auto& file : fs::directory_iterator(studio / "HUDs"))
            {
                if (file.path().extension() == ".json")
                {
                    const auto hud = LoadHudLayout(file.path());
                    const auto encoded = HudLayoutJson(hud);
                    CHECK(ParseHudLayout(encoded) == hud);
                    CHECK(HudLayoutJson(ParseHudLayout(encoded)) == encoded);
                }
            }
        }
    }
}

void EnvironmentFiles()
{
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / ("Environment_" + std::to_string(SDL_GetTicksNS()));
    const game_entry::ProjectData paths(dir);
    const auto file = paths.Resolve(DefinitionPaths::ScenePath("Field", DefinitionPaths::SceneFile::Environment));
    fs::create_directories(file.parent_path());
    EnvironmentDocument doc(paths, "Field", {});
    EnvironmentDesc desc;
    desc.time.hour = 9;
    std::ofstream(file) << EnvironmentJson(desc);
    CHECK(doc.Open(file.string()));
    CHECK(doc.Settings().time.hour == 9);
    auto edited = doc.Settings();
    edited.time.hour = 15;
    edited.meshRendering.defaults.toon = true;
    edited.meshRendering.characterOverrides["Master"].toon = false;
    CHECK(doc.Save(edited));
    CHECK(doc.Reload() && doc.Settings() == edited);
    std::ofstream(file) << EnvironmentJson(desc);
    CHECK(!doc.Save(edited) && doc.Settings() == edited);
    CHECK(doc.Reload() && doc.Settings().time.hour == 9);
    std::ofstream(file) << "{";
    CHECK(!doc.Reload() && doc.Settings().time.hour == 9);
    CHECK(!doc.Open((dir / "Missing.json").string()) && doc.Path() == file.string());
    fs::remove_all(dir);
}

void EnvironmentCacheEdits()
{
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("EnvironmentCache_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(root / "Data");
    DefinitionPaths paths(root, {root / "Data", {{DefinitionPaths::Scenes, "Levels"}}});
    auto catalog = std::make_shared<ParticleCatalog>();
    EnvironmentDesc initial;
    initial.time.hour = 8;
    EnvironmentPresetCache cache(initial, catalog);
    EnvironmentDocuments documents(cache, EnvironmentDocument(paths, "Field", initial));
    auto draft = initial;
    draft.time.hour = 19;
    CHECK(documents.Create("Dusk", draft));
    const auto dusk = paths.Directory(DefinitionPaths::Scenes) / "Field/Environments/Dusk.json";
    CHECK(fs::path(documents.Current().Path()) == dusk);
    CHECK(documents.OpenPreset("Default") && documents.Current().Settings() == initial && documents.Current().Path().empty());
    CHECK(cache.Select("Dusk") && cache.Current().desc == draft);
    draft.time.hour = 20;
    CHECK(documents.Save(draft));
    CHECK(cache.Select("Default") && cache.Select("Dusk"));
    CHECK(documents.Current().Settings() == draft);
    // 切り替えで競合検出用の原本も復元する。
    draft.time.hour = 21;
    CHECK(documents.Save(draft));
    std::ofstream(dusk) << "{";
    CHECK(!documents.Reload() && !documents.Save(initial));
    CHECK(cache.Select("Default") && cache.Select("Dusk") && documents.Current().Settings() == draft);
    draft.time.hour = 22;
    std::ofstream(dusk) << EnvironmentJson(draft);
    CHECK(documents.Reload());
    CHECK(cache.Select("Default") && cache.Select("Dusk") && documents.Current().Settings() == draft);
    draft.time.hour = 23;
    std::ofstream(dusk) << EnvironmentJson(draft);
    CHECK(cache.Select("Default") && documents.OpenPreset("Dusk"));
    CHECK(documents.Current().Settings() == draft);
    const auto defaultFile = DefinitionPaths::EnvironmentPreset("Field", "Default").generic_string();
    CHECK(documents.SaveAs(DefinitionPaths::EnvironmentPreset("Other", "Default").generic_string(), initial, false));
    CHECK(documents.Current().PresetID() == "Dusk" && fs::path(documents.Current().Path()) == dusk);
    CHECK(!documents.SaveAs(DefinitionPaths::Flow().generic_string(), initial, true));
    CHECK(!documents.SaveAs(defaultFile.substr(0, defaultFile.size() - 5), initial, true));
    CHECK(documents.Current().PresetID() == "Dusk");
    CHECK(documents.SaveAs(defaultFile, initial, true));
    CHECK(documents.Current().PresetID() == "Default");
    auto morning = initial;
    morning.time.hour = 6;
    CHECK(documents.SaveAs(DefinitionPaths::EnvironmentPreset("Field", "Morning").generic_string(), morning, false));
    CHECK(documents.Current().PresetID() == "Default" && documents.Current().Settings() == initial);
    CHECK(!documents.Create("Morning", initial));
    CHECK(cache.Select("Dusk"));
    initial.time.hour = 10;
    std::ofstream(paths.Resolve(defaultFile)) << EnvironmentJson(initial);
    CHECK(documents.OpenPreset("Default") && documents.Current().Settings() == initial);
    fs::remove_all(root);
    CHECK(cache.Select("Morning") && documents.Current().Settings() == morning);
    CHECK(cache.Select("Dusk") && documents.Current().Settings() == draft);
    CHECK(cache.Select("Default") && documents.Current().Settings() == initial);
    CHECK(!cache.Select("Unknown") && documents.Current().PresetID() == "Default");
}

void SceneAudioFiles()
{
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / ("SceneAudio_" + std::to_string(SDL_GetTicksNS()));
    const game_entry::ProjectData paths(dir);
    const auto file = paths.Resolve(DefinitionPaths::ScenePath("Field", DefinitionPaths::SceneFile::Audio));
    SceneAudioDocument audio(file.string());
    CHECK(audio.Settings().mode == BGMMode::Continue);
    SceneAudioDesc play{BGMMode::Play, "Definitions/BGM/Music.ogg", .5f, 1.f};
    CHECK(!SceneAudioDocument::SaveAs(paths, (dir / "Audio.json").string(), play));
    CHECK(!SceneAudioDocument((dir / "Audio.json").string()).Save(paths, play));
    CHECK(!fs::exists(dir / "Audio.json"));
    CHECK(audio.Save(paths, play));
    CHECK(!SceneAudioDocument::SaveAs(paths, file.string(), play));
    SceneAudioDocument other(file.string());
    CHECK(other.Reload(paths));
    CHECK(other.Settings() == play);
    CHECK(!audio.Save(paths, {BGMMode::Play, ""}));
    CHECK(!audio.Save(paths, {BGMMode::Play, "Definitions/BGM/../other.ogg"}));
    CHECK(!audio.Save(paths, {BGMMode::Play, play.file, 2}));
    CHECK(!audio.Save(paths, {BGMMode::Play, play.file, 1, -1}));
    CHECK(audio.Save(paths, {BGMMode::Stop}));
    CHECK(!other.Save(paths, play));
    CHECK(other.Reload(paths) && other.Settings().mode == BGMMode::Stop);
    CHECK(audio.Save(paths, {BGMMode::Continue}));
    CHECK(other.Reload(paths) && other.Settings().mode == BGMMode::Continue);
    // 同じ指定を C++、手書きの JSON、Gear の保存・別名保存から渡す。
    struct AudioScene final : IScene
    {
        AudioScene() : IScene("AudioTest") {}
        SceneAudioDesc desc;
        void DefineEnvironment() override { SetAudio(desc); }
    };
    toy::Application app;
    auto compare = [&](const SceneAudioDesc& desc, const std::string& text) {
        CHECK(ParseSceneAudio(text) == desc);
        CHECK(ParseSceneAudio(SceneAudioJson(desc)) == desc);
        AudioScene scene;
        scene.desc = desc;
        scene.Init({&app});
        CHECK(scene.HasCodeAudio() && scene.GetAudio().Settings() == desc);
        scene.Unload();
        std::ofstream(file) << text;
        CHECK(other.Reload(paths) && other.Settings() == desc);
        CHECK(other.Save(paths, desc));
        const auto saved = nlohmann::json::parse(std::ifstream(file));
        CHECK(saved == nlohmann::json::parse(text));
        const auto copy = paths.Resolve(DefinitionPaths::ScenePath("Copy", DefinitionPaths::SceneFile::Audio));
        CHECK(SceneAudioDocument::SaveAs(paths, copy.string(), desc));
        CHECK(nlohmann::json::parse(std::ifstream(copy)) == saved);
        fs::remove(copy);
        CHECK(other.Reload(paths) && other.Settings() == desc);
    };
    compare({BGMMode::Stop}, R"({"mode":"Stop"})");
    compare({BGMMode::Continue}, "{}");
    CHECK(ParseSceneAudio(R"({"mode":"Continue"})") == SceneAudioDesc{});
    compare({BGMMode::Play, "BGM/A.ogg"}, R"({"mode":"Play","file":"BGM/A.ogg"})");
    compare({BGMMode::Play, "Definitions/BGM/A.ogg", 0},
            R"({"mode":"Play","file":"Definitions/BGM/A.ogg","volume":0})");
    compare({BGMMode::Stop, play.file, .5f, 1},
            R"({"mode":"Stop","file":"Definitions/BGM/Music.ogg","volume":0.5,"fadeInSec":1})");
    auto resume = other.Settings();
    resume.mode = BGMMode::Play;
    CHECK(resume == play && other.Save(paths, resume));
    for (const auto* invalid : {
             R"({"bgm":{}})", R"({"mode":"Unknown"})", R"({"mode":"Play"})",
             R"({"mode":"Play","file":""})", R"({"mode":"Stop","file":null})",
             R"({"mode":"Stop","volume":false})", R"({"mode":"Continue","volume":2})",
             R"({"mode":"Play","file":"BGM/A.ogg","fadeInSec":-1})"})
    {
        std::ofstream(file) << invalid;
        CHECK(!other.Reload(paths) && other.Settings() == play);
    }
    CHECK(!other.Save(paths, play));
    fs::remove_all(dir);
}

void EnvironmentPresets()
{
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("PresetTest_" + std::to_string(SDL_GetTicksNS()));
    const auto scenes = root / "KitGear/Scenes";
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
    CHECK(EnvironmentDocument::ListPresets(game_entry::ProjectData(root.string()), "Field") == field);
    const std::vector<std::string> snow{"Default", "Storm"};
    CHECK(EnvironmentDocument::ListPresets(game_entry::ProjectData(root.string()), "Snow") == snow);
    CHECK(EnvironmentDocument::ListPresets(game_entry::ProjectData(root.string()), "Title") == std::vector<std::string>{"Default"});
    CHECK(EnvironmentDocument::ListPresets(game_entry::ProjectData(root.string()), "../Field").empty());
    std::ofstream(scenes / "Snow/Environments/Night.json") << data;
    const auto choices = flow_designer::ScanEnvironments(game_entry::ProjectData(root));
    CHECK(choices.size() == 3);
    const std::vector<std::string> shared{"Field", "Snow"};
    CHECK(choices.at("Night") == shared && choices.at("Storm").front() == "Snow");

    toy::kit::ScenarioFile draft;
    draft.New(game_entry::ProjectData(root), root / "KitGear/Scenarios", "Dusk");
    auto& node = draft.data.nodes[0];
    node.text = "Good evening";
    node.environment = "Night";
    draft.Save(game_entry::ProjectData(root), toy::kit::ProjectEvents(game_entry::ProjectData(root)));
    CHECK(LoadScenario(draft.file).lines.at("start").environment == "Night");
    node.environment = "Default";
    draft.Save(game_entry::ProjectData(root), toy::kit::ProjectEvents(game_entry::ProjectData(root)));
    CHECK(LoadScenario(draft.file).lines.at("start").environment == "Default");
    node.environment.reset();
    draft.Save(game_entry::ProjectData(root), toy::kit::ProjectEvents(game_entry::ProjectData(root)));
    CHECK(!LoadScenario(draft.file).lines.at("start").environment);
    fs::remove_all(root);
}

void EnvironmentFog()
{
    using toy::kit::detail::DecodeEnvironment;
    using toy::kit::detail::EncodeEnvironment;
    using toy::WeatherType;
    EnvironmentDesc d;
    d.lighting.sun.Position = Vector3::UnitY;
    d.lighting.sun.Target = Vector3::Zero;
    d.fog.base.MinDist = 2.f;
    d.fog.base.MaxDist = 200.f;
    auto old = EncodeEnvironment(d);
    old["fog"].erase("distanceScale");
    old["fog"].erase("weatherEnabled");
    d = DecodeEnvironment(old);
    CHECK(d.fog.distanceScale == 1.f && !d.fog.weatherEnabled);
    CHECK(d.FogFar(WeatherType::STORM) == 200.f);
    d.fog.distanceScale = 2.f;
    CHECK(d.FogFar(WeatherType::RAIN) == 400.f);
    d.fog.weatherEnabled = true;
    const auto copy = DecodeEnvironment(EncodeEnvironment(d));
    CHECK(copy.fog.base.MinDist == 2.f && copy.fog.base.MaxDist == 200.f);
    CHECK(copy.fog.weatherEnabled && copy.fog.distanceScale == 2.f);
    const float distances[] = {480, 400, 320, 240, 120, 160};
    for (int i = 0; i < 6; ++i)
    {
        CHECK(std::abs(copy.FogFar(static_cast<WeatherType>(i)) - distances[i]) < .001f);
    }
    for (auto sky : {SkyType::None, SkyType::Space})
    {
        d.sky = sky;
        auto restored = DecodeEnvironment(EncodeEnvironment(d));
        CHECK(restored.fog.weatherEnabled && restored.FogFactor(WeatherType::STORM) == 1.f);
        CHECK(restored.FogFar(WeatherType::STORM) == 400.f);
        restored.sky = SkyType::Weather;
        CHECK(std::abs(restored.FogFar(WeatherType::STORM) - 120.f) < .001f);
    }
    d.sky = SkyType::Weather;
    d.fog.base.MinDist = 150.f;
    CHECK(d.FogFar(WeatherType::STORM) > d.fog.base.MinDist && d.fog.base.MaxDist == 200.f);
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
            settings.Validate();
        }
        catch (const std::invalid_argument&)
        {
            return true;
        }
        return false;
    };
    CHECK(!rejects({}));
    CHECK(rejects({.time = {.hour = 24}}));
    CHECK(rejects({.weather = {.intensity = 1.1f}}));
    CHECK(rejects({.fog = {.distanceScale = 5.1f}}));
    EnvironmentDesc invalid;
    invalid.lighting.sun.Position = invalid.lighting.sun.Target;
    CHECK(rejects(invalid));
    invalid = {};
    auto& light = invalid.lighting.localLights.emplace_back();
    light.type = LocalLightType::Spot;
    light.target = light.position;
    CHECK(rejects(invalid));
    light.target = Vector3::UnitZ;
    light.innerAngle = 45;
    CHECK(rejects(invalid));
    light.outerAngle = 45;
    CHECK(!rejects(invalid));
    EnvironmentDesc many;
    many.lighting.localLights.resize(100);
    CHECK(ParseEnvironment(EnvironmentJson(many)).lighting.localLights == many.lighting.localLights);
}

void MeshRenderingSettings()
{
    const auto env = ParseEnvironment(R"({"meshRendering":{
        "toon":true,"outline":{"factor":1.05,"color":[0.2,0.4,0.6]},
        "characterOverrides":{"Toby":{"toon":false,"outline":{"factor":1}},"Master":{"outline":{"color":[1,0,0]}}}
    }})");
    bool rejectedLegacy{};
    try
    {
        ParseEnvironment(R"({"characterRendering":{"toon":true}})");
    }
    catch (const std::invalid_argument&)
    {
        rejectedLegacy = true;
    }
    CHECK(rejectedLegacy);
    const auto& styles = env.meshRendering;
    CHECK(styles.Resolve("Other") == styles.defaults);
    const auto toby = styles.Resolve("Toby");
    CHECK(!toby.toon && toby.outlineFactor == 1.f && toby.outlineColor == styles.defaults.outlineColor);
    const auto master = styles.Resolve("Master");
    CHECK(master.toon && master.outlineFactor == 1.05f && master.outlineColor == Vector3(1, 0, 0));
    CHECK(ParseEnvironment(EnvironmentJson(env)) == env);
    for (const auto* bad : {R"({"overrides":{}})", R"({"toon":0})", R"({"outline":{"factor":1.3}})", R"({"outline":{"color":[1,2,0]}})",
                            R"({"characterOverrides":{"../Bad":{}}})", R"({"characterOverrides":{"Toby":{"unknown":1}}})"})
    {
        bool rejected{};
        try
        {
            ParseEnvironment(std::string(R"({"meshRendering":)") + bad + "}");
        }
        catch (const std::invalid_argument&)
        {
            rejected = true;
        }
        CHECK(rejected);
    }
}

void EnvironmentDefaults()
{
    using toy::kit::detail::EncodeEnvironment;
    using toy::kit::detail::DecodeEnvironment;
    EnvironmentDesc d;
    CHECK(EnvironmentJson(ParseEnvironment("{}")) == EnvironmentJson(d));
    const auto sparse = ParseEnvironment(R"({"sky":"Space","lighting":{"automatic":false,"localLights":[{"type":"Point"}]}})");
    CHECK(sparse.lighting.automatic == false && sparse.lighting.localLights[0].name == LocalLightDesc{}.name);
    CHECK(sparse.sky == SkyType::Space && sparse.space.starDensity == d.space.starDensity);
    CHECK(d.time.hour == 12 && d.time.minute == 0 && d.time.scale == 60);
    CHECK(d.time.running && !d.time.restoreOnExit);
    CHECK(d.weather.type == toy::WeatherType::CLEAR && d.weather.intensity == 1 && d.weather.overlay);
    CHECK(!d.lighting.automatic.has_value() && d.ResolveAutomaticLighting() && d.lighting.intensity == 1 && d.lighting.localLights.empty());
    CHECK(d.fog.distanceScale == 1 && !d.fog.weatherEnabled);
    d.time = {.hour = 14, .minute = 43, .scale = 0, .running = false};
    d.lighting.localLights.push_back({.name = "Lamp", .enabled = false});
    const auto json = EncodeEnvironment(d);
    CHECK(json.at("time").at("scale") == 0);
    CHECK(!json.contains("localLights"));
    CHECK(json.at("lighting").at("localLights").at(0).at("name") == "Lamp");
    const auto copy = DecodeEnvironment(json);
    CHECK(copy.time.hour == 14 && copy.time.minute == 43 && !copy.time.running && copy.time.scale == 0);
    CHECK(!copy.lighting.localLights.at(0).enabled);
    d.lighting.localLights.push_back({.name = "Spot", .type = LocalLightType::Spot});
    CHECK(ParseEnvironment(detail::EncodeEnvironment(d).dump()).lighting.localLights == d.lighting.localLights);
    CHECK(EncodeEnvironment(copy) == json);
}

void DialogueStagingSettings()
{
    const auto file = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() /
                      "Game/OniTaiji/KitGear/Scenes/Prologue/Layout.json";
    const auto document = LoadSceneLayout(file.string());
    CHECK(document && document->desc.staging);
    auto layout = document->desc;
    auto& stage = *layout.staging;
    CHECK(stage.first == "Momotaro" && stage.second == "Master" && stage.duration == 0.f);
    std::swap(layout.npcs[0].type, layout.npcs[1].type);
    CHECK(ParseSceneLayout(SceneLayoutJson(layout)) == layout);
    auto reject = [&](DialogueStaging invalid) {
        auto copy = layout;
        copy.staging = invalid;
        try { SceneLayoutJson(copy); CHECK(false); }
        catch (const std::invalid_argument&) {}
    };
    auto invalid = stage;
    invalid.second = stage.first;
    reject(invalid);
    invalid = stage;
    invalid.eye = "Missing";
    reject(invalid);
    invalid = stage;
    invalid.duration = -1.f;
    reject(invalid);
    const auto env = ParseEnvironment(R"({"postEffect":{"type":"Sepia","intensity":0.5}})");
    CHECK(env.postEffect && env.postEffect->type == toy::PostEffectType::Sepia);
    CHECK(ParseEnvironment(EnvironmentJson(env)) == env);
    for (auto value : {R"({"type":"Unknown","intensity":1})", R"({"type":"Sepia","intensity":2})"})
    {
        try { ParseEnvironment(std::string("{\"postEffect\":") + value + "}"); CHECK(false); }
        catch (const std::invalid_argument&) {}
    }
}

void EnvironmentSkies()
{
    using toy::kit::detail::EncodeEnvironment;
    using toy::kit::detail::DecodeEnvironment;
    EnvironmentDesc d;
    d.lighting.sun.Position = Vector3::UnitY;
    d.lighting.sun.Target = Vector3::Zero;
    d.fog.base.MinDist = 1;
    d.fog.base.MaxDist = 100;
    for (auto sky : {SkyType::Weather, SkyType::None, SkyType::Space})
    {
        for (auto mode : {std::optional<bool>{}, std::optional{true}, std::optional{false}})
        {
            auto code = d;
            code.sky = sky;
            code.lighting.automatic = mode;
            const auto saved = EncodeEnvironment(code);
            CHECK(saved.at("lighting").contains("automatic") == mode.has_value());
            CHECK(nlohmann::json::parse(EnvironmentJson(code)) == saved);
            auto loaded = ParseEnvironment(saved.dump());
            CHECK(loaded.lighting.automatic == mode);
            CHECK(code.ResolveAutomaticLighting() == mode.value_or(sky == SkyType::Weather));
            CHECK(loaded.ResolveAutomaticLighting() == code.ResolveAutomaticLighting());
            loaded.sky = sky == SkyType::Weather ? SkyType::Space : SkyType::Weather;
            CHECK(loaded.ResolveAutomaticLighting() == mode.value_or(sky != SkyType::Weather));
        }
    }
    auto root = EncodeEnvironment(d);
    root.erase("sky");
    root["weather"].erase("intensity");
    root["time"].erase("restoreOnExit");
    CHECK(DecodeEnvironment(root).ResolveAutomaticLighting());
    CHECK(DecodeEnvironment(root).sky == SkyType::Weather);
    auto obsolete = root;
    obsolete["weather"]["dome"] = false;
    bool rejected = false;
    try
    {
        DecodeEnvironment(obsolete);
    }
    catch (const std::invalid_argument&)
    {
        rejected = true;
    }
    CHECK(rejected);
    root["sky"] = "None";
    const auto noDome = DecodeEnvironment(root);
    CHECK(noDome.sky == SkyType::None && !noDome.ResolveAutomaticLighting());

    auto manual = root;
    manual["lighting"]["automatic"] = true;
    CHECK(DecodeEnvironment(manual).ResolveAutomaticLighting());

    root["sky"] = "Space";
    root["space"] = {{"rotationSpeed", -0.25}};
    d = DecodeEnvironment(root);
    CHECK(d.sky == SkyType::Space && d.space.rotationSpeed == -0.25f);
    CHECK(d.space.starDensity == toy::SpaceDomeSettings{}.starDensity);
    CHECK(!d.ResolveAutomaticLighting() && !d.time.restoreOnExit && d.weather.intensity == 1.f);
    d.lighting.automatic = true;
    d.time.restoreOnExit = true;
    d.weather.intensity = .25f;
    d.space.starDensity = 0.4f;
    d.space.starBrightness = 1.5f;
    d.space.nebulaStrength = 0.8f;
    d.weather.type = toy::WeatherType::SNOW;
    auto saved = EncodeEnvironment(d);
    CHECK(!saved["weather"].contains("dome") && saved["sky"] == "Space");
    CHECK(!saved.contains("bgm"));
    CHECK(!saved.contains("nameBoard"));
    CHECK(!saved.contains("postEffect"));
    const auto copy = DecodeEnvironment(saved);
    CHECK(copy.lighting.automatic == true && copy.time.restoreOnExit && copy.weather.intensity == .25f);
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
    CHECK(copy.sky == SkyType::Space && copy.weather.type == toy::WeatherType::SNOW);
    CHECK(copy.space.starDensity == 0.4f && copy.space.starBrightness == 1.5f);
    CHECK(copy.space.nebulaStrength == 0.8f && copy.space.rotationSpeed == -0.25f);
    for (const auto* invalid : {R"({"sky":"Unknown"})", R"({"space":{"starDensity":2}})",
                                R"({"lighting":{"pointLights":[]}})", R"({"lighting":{"localLights":[{"type":"Other"}]}})",
                                R"({"lighting":{"sun":{"typo":0}}})", R"({"time":{"timeScale":1}})"})
    {
        bool rejected = false;
        try
        {
            ParseEnvironment(invalid);
        }
        catch (const std::invalid_argument&)
        {
            rejected = true;
        }
        CHECK(rejected);
    }
}

void SpawnDifficultySettings()
{
    namespace fs = std::filesystem;
    const auto project = fs::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji";
    const auto doc = LoadSpawnDifficulty(project / "KitGear/Difficulty.json");
    CHECK(doc.active == "Normal" && doc.presets.size() == 3);
    const auto restored = ParseSpawnDifficulty(SpawnDifficultyJson(doc));
    CHECK(restored.active == doc.active && restored.presets == doc.presets && !restored.source);
    CHECK(restored.Selected() == doc.presets.at("Normal"));
    SpawnerDesc original;
    original.points.resize(7);
    original.points[0].respawnDelaySec = 4;
    auto easy = original;
    doc.presets.at("Easy").Apply(easy);
    CHECK(easy.points.size() == 4 && easy.respawnDelaySec == 15 && easy.points[0].respawnDelaySec == 6);
    CHECK(!easy.points[1].respawnDelaySec);
    auto normal = original;
    doc.presets.at(doc.active).Apply(normal);
    CHECK(normal.points.size() == 6 && normal.respawnDelaySec == 10);
    SpawnDifficultyDesc{0, 1}.Apply(normal);
    CHECK(normal.points.empty());

    const auto root = fs::temp_directory_path() / ("Difficulty_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(root);
    const DefinitionPaths paths(root, {root, {}});
    const auto file = paths.Resolve(DefinitionPaths::Difficulty());
    auto draft = LoadSpawnDifficulty(file);
    CHECK(!draft.source);
    draft.presets = doc.presets;
    draft.active = "Hard";
    SaveSpawnDifficulty(paths, draft);
    const auto loaded = LoadSpawnDifficulty(file);
    CHECK(loaded.active == "Hard" && loaded.presets.at("Hard").respawnTimeScale == .7f);
    for (const auto invalid : {SpawnDifficultyDesc{-1, 1}, SpawnDifficultyDesc{1.1, 1}, SpawnDifficultyDesc{1, 0}})
    {
        try { invalid.Apply(original); CHECK(false); }
        catch (const std::invalid_argument&) {}
        CHECK(original.points.size() == 7 && original.respawnDelaySec == 10);
        draft.presets["Hard"] = invalid;
        try { SaveSpawnDifficulty(paths, draft); CHECK(false); }
        catch (const std::invalid_argument&) {}
    }
    CHECK(LoadSpawnDifficulty(file).source == loaded.source);
    fs::remove_all(root);
}
} // namespace

void RunEnvironmentTests()
{
    SpawnDifficultySettings();
    ProjectSceneRoundTrips();
    const auto defaults = ParseSceneLayout("{}");
    CHECK(defaults.allowPause && !defaults.debugDraw && !defaults.boundaryColor &&
          defaults.capturePresets.empty() && !defaults.dialogueStyle);
    for (const auto* invalid : {R"({"boundaryColor":[0,2,0]})", R"({"capturePresets":["A","A"]})",
                                R"({"capturePresets":["../A"]})", R"({"allowPause":"false"})",
                                R"({"dialogueStyle":{"fontSize":24,"choiceWidth":0}})"})
    {
        try { ParseSceneLayout(invalid); CHECK(false); }
        catch (const std::invalid_argument&) {}
    }
    EnvironmentFiles();
    EnvironmentCacheEdits();
    SceneAudioFiles();
    EnvironmentPresets();
    MeshRenderingSettings();
    EnvironmentDefaults();
    DialogueStagingSettings();
    EnvironmentSkies();
    CodeEnvironmentValidation();
    EnvironmentFog();
}
} // namespace tests
