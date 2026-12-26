#include "KitCore/ProjectDefaultsJson.h"
#include "KitCharacter/CharacterAsset.h"
#include "KitUI/HUD/HudJson.h"
#include "../../Game/ProjectData.h"
#include "../../Game/StarRelay/Scenes/RunScene.h"
#include "KitCharacter/CharacterRuntime.h"
#include "TestSupport.h"
#include "TestBody.h"
#include "../../Game/StarRelay/Scenes/SceneChecks.h"
#include "KitCore/ProjectPaths.h"
#include "KitScene/IScene.h"
#include "KitCharacter/CharacterFile.h"
#include <algorithm>
#include <fstream>
#include <filesystem>
#include "Utils/JsonHelper.h"

namespace tests {
namespace {
using namespace toy::kit;

void Defaults()
{
    using namespace game_entry::StarRelay;
    CHECK(ParseProjectDefaults("{}") == ProjectDefaults{});
    CHECK(ParseProjectDefaults(ProjectDefaultsJson()) == ProjectDefaults{});
    const auto defaults = ParseProjectDefaults(R"({
        "character":{"vision":{"fov":75,"distance":22},"footstepVolume":0},
        "environment":{"time":{"running":false}},
        "layout":{"markers":[{"id":"Extra","position":[0,0,0]}]},
        "audio":{"volume":0},
        "hud":{"slots":[{"id":"Extra","type":"Panel","layout":{"size":[20,20]}}]}
    })");
    CHECK(ParseProjectDefaults(ProjectDefaultsJson(defaults)) == defaults);
    CHECK(MakeToby(defaults.character).vision.fov == 75);
    CHECK(MakeMaster(defaults.character).vision.distance == 22);
    CHECK(MakeToby(defaults.character).vision.distance == 40);
    CHECK(defaults.character.vision.distance == 22);
    ProjectDefaults run;
    run.character = MakeToby({});
    run.layout = MakeRunLayout({});
    run.hud = MakeRunHud({});
    run.environment.lighting.automatic = false;
    run.audio.mode = BGMMode::Stop;
    CHECK(ParseProjectDefaults(ProjectDefaultsJson(run)) == run);
    CHECK(!defaults.environment.time.running && defaults.audio.volume == 0);
    CHECK(defaults.character.vision.fov == 75 && defaults.character.vision.distance == 22);
    CHECK(defaults.layout.markers.front().id == "Extra" && defaults.hud.slots.front().id == "Extra");
    const auto repo = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    const DefinitionPaths sample(repo, {repo / "doc/reference/toykit", {}});
    CHECK(std::filesystem::is_regular_file(sample.Resolve(DefinitionPaths::Defaults())));
    CHECK(LoadProjectDefaults(sample) == ProjectDefaults{});
    for (const auto* bad : {R"({"unknown":1})", R"({"character":{"vision":{"unknown":0}}})",
                            R"({"audio":{"volume":2}})", R"({"hud":{"slots":false}})",
                            R"({"character":{"model":"../bad"}})", R"({"hud":{"version":2}})"})
    {
        bool rejected = false;
        try
        {
            ParseProjectDefaults(bad);
        }
        catch (const std::invalid_argument&)
        {
            rejected = true;
        }
        CHECK(rejected);
    }
}

void DeliveryRegistration()
{
    using namespace toy::kit::character;
    const auto game = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "Game/StarRelay";
    CHECK(!std::filesystem::exists(game / "KitGear"));
    CHECK(!std::filesystem::exists(game / "Scripts"));
    CHECK(game_entry::ProjectData(game).BehaviorScript("GameBehaviorScripts/../Welcome.lua").empty());
    CHECK(game_entry::ProjectData(game).BehaviorScript("GameBehaviorScripts//Welcome.lua").empty());
    toy::AssetManager assets;
    ProjectPaths::Mount(assets, game);
    const auto toby = game_entry::StarRelay::MakeToby({});
    CHECK(character::ParseCharacter(character::CharacterJson(toby)) == toby);
    CHECK(toby.id == "Toby" && toby.name == "Toby");
    CHECK(toby.role == CharacterRole::Player && !toby.combat.has_value() && toby.player && !toby.player->lockOn.has_value() && !toby.ResolveLockOn());
    CHECK(!toby.player->motions.idle && !toby.player->motions.run);
    const auto clips = toby.ResolvePlayerMotions();
    CHECK(clips.idle == 17 && clips.run == 11 && clips.jump == 4 && clips.lockOnMove == 19);
    CHECK(clips.attack == 13 && clips.hitReact == 2 && clips.death == 0);
    const auto player = runtime::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), toby).registry;
    CHECK(toby.stateGraph.empty() && player.GraphId(toby) == "Courier");
    const auto& courier = player.nativeGraphs.at("Courier");
    CHECK(courier.initial == "Field" && courier.states.size() == 1 && courier.transitions.empty());
    CHECK(courier.states.front().behavior == "StarRelay.Courier" && courier.states.front().implementation == "C++");
    ValidateCharacterGraph(player, toby, courier);
    const auto master = game_entry::StarRelay::MakeMaster({});
    CHECK(character::ParseCharacter(character::CharacterJson(master)) == master);
    CHECK(master.id == "Master" && master.role == CharacterRole::NPC && !master.combat.has_value());
    const auto resolver = runtime::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), master);
    auto& registry = resolver.registry;
    CHECK(master.stateGraph.empty() && registry.GraphId(master) == "Receptionist");
    const auto& definition = registry.nativeGraphs.at("Receptionist");
    CHECK(definition.initial == "Waiting" && definition.states.size() == 2);
    CHECK(definition.states.at(1).implementation == "C++");
    ValidateCharacterGraph(registry, master, definition);
    auto patrol = registry;
    patrol.assignments.at(master.id) = "ReceptionistPatrol";
    ValidateCharacterGraph(patrol, master, patrol.nativeGraphs.at("ReceptionistPatrol"));
    for (const auto* id : {"StarRelay.Courier", "StarRelay.Welcome", "StarRelay.Patrol"})
    {
        const auto& behavior = registry.behaviors.at(id);
        CHECK(behavior.create && behavior.script.empty());
    }
    auto missing = registry;
    auto rejects = [&](const std::string& id) {
        try
        {
            ValidateCharacterGraph(missing, master, definition);
        }
        catch (const std::invalid_argument& e)
        {
            return std::string(e.what()).find(id) != std::string::npos;
        }
        return false;
    };
    missing.behaviors.erase("StarRelay.Welcome");
    CHECK(rejects("StarRelay.Welcome"));
    missing = registry;
    missing.conditions.erase("StarRelay.InDeliveryRange");
    CHECK(rejects("StarRelay.InDeliveryRange"));
    auto greeting = ResolveBehavior(resolver, definition.states.at(1), master.id);
    CHECK(greeting->PrepareEnter().empty());
    auto absent = resolver;
    absent.paths = game_entry::ProjectData(game);
    auto row = definition.states.at(1);
    row.implementation = "Lua";
    absent.registry.behaviors.at(row.behavior).script = "Missing.lua";
    bool rejected = false;
    try { ResolveBehavior(absent, row, master.id); }
    catch (const std::runtime_error& e) { rejected = std::string(e.what()).find("Missing.lua") != std::string::npos; }
    CHECK(rejected);
}

void SceneChecks()
{
    namespace fs = std::filesystem;
    using namespace game_entry::StarRelay;
    const auto game = fs::path(__FILE__).parent_path().parent_path().parent_path() / "Game/StarRelay";
    toy::Application app;
    ProjectPaths::Mount(*app.GetAssetManager(), game);
    const auto base = ProjectPaths::Base(*app.GetAssetManager());
    CHECK(game_entry::ProjectData(base).BehaviorScript("GameBehaviorScripts/Welcome.lua") == game / "KitGear/Scripts/GameBehaviors/Welcome.lua");
    auto scene = MakeRunLayout({});
    CHECK(scene.playArea && scene.grounds.size() == 1);
    CHECK(scene.markers.size() == 14 && scene.Markers().Routes("Spikes").size() == 3);
    CHECK(scene.player && scene.player->type == "Toby" && scene.player->onTop);
    CHECK(scene.npcs.size() == 1 && scene.npcs.front().onTop);
    const auto starCount = std::ranges::distance(scene.Markers().Group("Stars"));
    auto phases = MakeRunPhases(static_cast<int>(starCount));
    const auto& masterID = scene.npcs.front().targetId;
    phases.Validate();
    phases.ValidateReferences({}, {masterID}, [](const auto&) { return false; });
    PhaseController progress;
    progress.Start(std::move(phases));
    CHECK(progress.Current() == "Collect" && !progress.State()->Present(masterID));
    const Event star{.name="Item.Collected", .payload={{"itemId","Star"}}};
    CHECK(!progress.HandleEvent({.name="Item.Collected", .payload={{"itemId","Coin"}}}));
    for (size_t i = 1; i < starCount; ++i) CHECK(!progress.HandleEvent(star));
    CHECK(progress.HandleEvent(star));
    CHECK(progress.Current() == "Deliver" && progress.State()->Present(masterID));
    CHECK(!progress.HandleEvent(star));
    auto hud = MakeRunHud({});
    CHECK(ParseSceneLayout(SceneLayoutJson(scene)) == scene);
    CHECK(ParseHudLayout(HudLayoutJson(hud)) == hud);
    const auto rects = hud.Resolve({Vector2::Zero, Vector2(1280, 720)});
    CHECK(rects.size() == 7 && rects.at("Controls").pos.y == 669);
    CHECK(rects.at("Pulse").size.x == 285 && rects.at("Deliver").pos.x == 515);
    SceneDiagnostics report{DefinitionPaths(*app.GetAssetManager()), "Run (C++ Layout)", "Run (C++ HUD)"};
    report.CheckLayout(scene, {});
    HudBindings bindings;
    bindings.BindText("Score", [] { return "Score"; });
    bindings.BindText("Goal", [] { return "Goal"; });
    bindings.BindText("Controls", [] { return "Controls"; });
    bindings.BindGauge("Pulse", [] { return .5f; });
    bindings.ShowTextWhen("Deliver", [](auto&) { return true; });
    report.CheckHud(hud, bindings);
    CheckRunLayout(scene, {}, report);
    CheckRunHud(hud, report);
    CHECK(!report.layoutBlocked && report.issues.empty());

    auto has = [&](const std::string& file, const std::string& id, const std::string& text) {
        return std::ranges::any_of(report.issues, [&](const std::string& issue) {
            return issue.find(file) != std::string::npos && issue.find("[" + id + "]") != std::string::npos &&
                   issue.find(text) != std::string::npos;
        });
    };
    auto wrongID = scene;
    wrongID.npcs.front().targetId = "Other";
    SceneDiagnostics invalidTarget{report.paths};
    CheckRunLayout(wrongID, {}, invalidTarget);
    CHECK(invalidTarget.layoutBlocked);
    scene.grounds.front().model = "ToyKit/Terrain/Missing.glb";
    scene.npcs.clear();
    scene.markers.clear();
    MarkerDesc start{"Spike", Vector3(30,0,0)};
    start.group = "Spikes";
    scene.markers.push_back(start);
    report.CheckLayout(scene, {});
    CheckRunLayout(scene, {}, report);
    CHECK(report.layoutBlocked);
    CHECK(has("Run (C++ Layout)", "ground[0]", "Missing.glb"));
    CHECK(has("Run (C++ Layout)", "Master", "missing") && has("Run (C++ Layout)", "Stars", "no stars"));
    CHECK(has("Run (C++ Layout)", "Spike", "outside") && has("Run (C++ Layout)", "Spike", "destination"));
    auto& score = hud.slots.front().children.front();
    CHECK(score.id == "Score" && score.widget);
    score.type = HudSlotType::Gauge;
    score.widget->font = "ToyKit/Font/Missing.ttf";
    report.CheckHud(hud, bindings);
    CheckRunHud(hud, report);
    CHECK(has("Run (C++ HUD)", "Score", "expected Text, got Gauge"));
    CHECK(has("Run (C++ HUD)", "Score", "Missing.ttf"));
    score.type = HudSlotType::Text;
    score.widget.reset();
    bindings.BindGauge("Missing", [] { return 1.f; });
    report.CheckHud(hud, bindings);
    CHECK(has("Run (C++ HUD)", "Score", "enable Create widget"));
    CHECK(has("Run (C++ HUD)", "Missing", "missing HUD slot"));

    std::string error;
    CHECK(!ParseSceneLayoutDocument("Layout.json", R"({"markers":[{"id":"RouteA","position":[0,0,0],
          "route":{"to":"Gone"}}]})", error));
    CHECK(error.find("RouteA") != std::string::npos && error.find("Gone") != std::string::npos);
}
} // namespace

void RunStarRelayTests()
{
    Defaults();
    DeliveryRegistration();
    SceneChecks();
}
} // namespace tests
