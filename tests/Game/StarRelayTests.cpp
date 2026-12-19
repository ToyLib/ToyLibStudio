#include "../../Game/StarRelay/Scenes/RunScene.h"
#include "KitCharacter/CharacterRuntime.h"
#include "TestSupport.h"
#include "TestBody.h"
#include "../../Game/StarRelay/Scenes/SceneChecks.h"
#include "KitStudio/StudioPaths.h"
#include "KitCharacter/NPCRegistry.h"
#include "KitScript/LuaBehavior.h"
#include "KitScene/IScene.h"
#include <algorithm>
#include <fstream>
#include <filesystem>
#include "Utils/JsonHelper.h"

namespace tests {
namespace {
using namespace toy::kit;

void DeliveryRegistration()
{
    using namespace toy::kit::character;
    const auto game = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "Game/StarRelay";
    const auto master = ReadCharacter(game / "Studio/Characters/Master.json");
    const auto assets = game / "Assets";
    const auto registry = runtime::CharacterRegistry::ForProject(game, master);
    const auto definition = runtime::ReadDefinition(game / "Studio/StateGraphs/Receptionist.json");
    registry.Validate(master, definition);
    const auto& api = LuaAPIRegistry::Published("StarRelay");
    CHECK(std::ranges::any_of(api, [](const auto& item) {
        return item.name == "watchCourier" && item.event == "onWelcome" &&
            item.AvailableIn(LuaAPIRegistry::Scope::Notify) && !item.AvailableIn(LuaAPIRegistry::Scope::Player);
    }));
    auto missing = registry;
    auto rejects = [&](const std::string& id) {
        try { missing.Validate(master, definition); }
        catch (const std::invalid_argument& e) { return std::string(e.what()).find(id) != std::string::npos; }
        return false;
    };
    missing.behaviors.erase("StarRelay.Welcome");
    CHECK(rejects("StarRelay.Welcome"));
    missing = registry;
    missing.conditions.erase("StarRelay.InDeliveryRange");
    CHECK(rejects("StarRelay.InDeliveryRange"));
    runtime::CharacterRegistry noFiles;
    game_entry::StarRelay::RegisterDelivery(noFiles, game / "MissingAssets");
    CHECK(noFiles.behaviors.at("StarRelay.Welcome").create({})->PrepareEnter().find("Welcome.lua") != std::string::npos);

    // ゲーム API を渡さない環境では同じファイルでも呼び出せない。
    toy::Application app;
    Body body(app);
    LuaBehavior unbound(assets / game_entry::StarRelay::WelcomeScript);
    unbound.OnStart(body);
    CHECK(unbound.IsReady() && !unbound.Notify("onWelcome"));
    CHECK(unbound.LastError().find("watchCourier") != std::string::npos);
}

void SceneChecks()
{
    namespace fs = std::filesystem;
    using namespace game_entry::StarRelay;
    const auto game = fs::path(__FILE__).parent_path().parent_path().parent_path() / "Game/StarRelay";
    toy::Application app;
    StudioPaths::MountProject(*app.GetAssetManager(), game);
    auto scene = LoadSceneDesc((game / "Studio/Scenes/Run/Layout.json").string());
    CHECK(scene && scene->playArea);
    auto hud = LoadSceneHud(game, "Run");
    SceneDiagnostics report{*app.GetAssetManager(), scene->sourcePath, "HUDs/Run.json"};
    report.CheckLayout(*scene);
    HudBindings bindings;
    bindings.BindText("Score", [] { return "Score"; });
    bindings.BindText("Goal", [] { return "Goal"; });
    bindings.BindText("Controls", [] { return "Controls"; });
    bindings.BindGauge("Pulse", [] { return .5f; });
    bindings.ShowTextWhen("Deliver", [](auto&) { return true; });
    report.CheckHud(hud, bindings);
    CheckRunLayout(*scene, {}, report);
    CheckRunHud(hud, report);
    CHECK(!report.layoutBlocked && report.issues.empty());

    auto has = [&](const std::string& file, const std::string& id, const std::string& text) {
        return std::ranges::any_of(report.issues, [&](const std::string& issue) {
            return issue.find(file) != std::string::npos && issue.find("[" + id + "]") != std::string::npos &&
                   issue.find(text) != std::string::npos;
        });
    };
    scene->grounds.front().model = "ToyKit/Terrain/Missing.glb";
    scene->npcs.clear();
    scene->markers.clear();
    SceneMarker start{"Spike", Vector3(30,0,0)};
    start.group = "Spikes";
    scene->markers.push_back(start);
    report.CheckLayout(*scene);
    CheckRunLayout(*scene, {}, report);
    CHECK(report.layoutBlocked);
    CHECK(has("Layout.json", "ground[0]", "Missing.glb"));
    CHECK(has("Layout.json", "Master", "missing") && has("Layout.json", "Stars", "no stars"));
    CHECK(has("Layout.json", "Spike", "outside") && has("Layout.json", "Spike", "destination"));
    auto& score = hud.slots.front().children.front();
    CHECK(score.id == "Score" && score.widget);
    score.type = HudSlotType::Gauge;
    score.widget->font = "ToyKit/Font/Missing.ttf";
    report.CheckHud(hud, bindings);
    CheckRunHud(hud, report);
    CHECK(has("Run.json", "Score", "expected Text, got Gauge"));
    CHECK(has("Run.json", "Score", "Missing.ttf"));
    score.type = HudSlotType::Text;
    score.widget.reset();
    bindings.BindGauge("Missing", [] { return 1.f; });
    report.CheckHud(hud, bindings);
    CHECK(has("Run.json", "Score", "enable Create widget"));
    CHECK(has("Run.json", "Missing", "missing HUD slot"));

    std::string error;
    CHECK(!ParseSceneLayout("Layout.json", R"({"markers":[{"id":"RouteA","position":[0,0,0],
          "route":{"to":"Gone"}}]})", error));
    CHECK(error.find("RouteA") != std::string::npos && error.find("Gone") != std::string::npos);
}
} // namespace

void RunStarRelayTests()
{
    DeliveryRegistration();
    SceneChecks();
}
} // namespace tests
