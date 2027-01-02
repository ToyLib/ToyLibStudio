#include "KitCore/Flow/FlowJson.h"
#include "KitCore/Flow/FlowProject.h"
#include "../../Game/ProjectData.h"
#include "TestSupport.h"
#include "KitScenario/Phase/PhaseHistory.h"
#include "KitScenario/ScenarioPlayer.h"
#include "KitScenario/ScenarioJson.h"
#include "../../Game/StarRelay/Entry.h"
#include "Launcher/Launcher.h"
#include "Launcher/LauncherWindow.h"
#include "Launcher/SceneSetup.h"
#include "Launcher/AssetLaunch.h"
#include "KitCore/Application/GameApplication.h"
#include "Asset/AssetManager.h"
#include <array>
#include <chrono>
#include <fstream>
#include <SDL3/SDL_init.h>

namespace
{
enum class ExpectedUI { Debug, Full };
toy::launcher::LaunchRequest selection;
int lastSelected = -1;

struct Game : toy::kit::GameApplication
{
    explicit Game(decltype(toy::kit::ProjectPaths::Mount)& mount = toy::kit::ProjectPaths::Mount)
        : GameApplication("Example", {}, mount) {}
    using GameApplication::InitGame;
    using GameApplication::ShutdownGame;

    std::string ConfigureGame(toy::kit::GameFlow& flow) override
    {
        CHECK(!flow.RegisterScene<toy::kit::IScene>("../Invalid"));
        for (auto id : {"Title", "Run", "Unvisited"})
        {
            CHECK(flow.RegisterScene<toy::kit::IScene>(id));
        }
        return "Title";
    }
};

std::unique_ptr<toy::Application> CreateGame()
{
    return std::make_unique<Game>();
}

void CheckGear(toy::Application& app, ExpectedUI expected)
{
    auto* ui = toy::kit::gear::ImGuiSystem::Get(app);
    CHECK(ui);
    // 作品のビルド選択や実ファイルに依存せず、管理対象のプロジェクトを模擬する。
    app.GetAssetManager()->Mount(toy::Mount::Definitions, std::filesystem::current_path());
    app.SetDeveloperMode(false);
    CHECK(!ui->CanEditScenes());
    app.SetDeveloperMode(true);
    CHECK(ui->CanEditScenes() == (expected == ExpectedUI::Full));
}
}

// ウィンドウを開かずに、選択行を起動処理へ渡す。
namespace toy::launcher
{
LaunchRequest RunLauncherWindow(std::span<const LaunchRow> games, std::span<const LaunchRow> tools,
                                int selected, bool& cancelled, const char*)
{
    CHECK(games.size() == 3 && games[1].id == "StarRelay");
    CHECK(tools.size() == 2 && tools[0].id == "AssetDesigner" && tools[1].id == "FlowDesigner");
    CHECK(games[0].badge && std::string_view(games[0].badge) == "Gear");
    CHECK(!games[1].badge && !games[2].badge);
    CHECK(games[1].frameworkBadge && std::string_view(games[1].frameworkBadge) == "ToyKit");
    CHECK(!games[2].frameworkBadge);
    lastSelected = selected;
    cancelled = selection.row < 0;
    return selection;
}
}

namespace tests
{
void RunLaunchModeTests()
{
    using namespace toy;
    static const GameRegistration games[] = {
        {.id = "OniTaiji", .label = "Oni", .create = []() -> std::unique_ptr<Application> {
            return std::make_unique<Game>(game_entry::ProjectData::Mount);
        }, .setup = launcher::SetupGame, .mount = game_entry::ProjectData::Mount},
        {.id = "StarRelay", .label = "Star", .create = CreateGame, .frameworkBadge = "ToyKit"},
        {.id = "StarRelayRaw", .label = "Raw", .create = []() -> std::unique_ptr<Application> { return std::make_unique<Application>(); }, .setup = launcher::SetupGame},
        {.id = "AssetDesigner", .label = "Asset Designer", .create = CreateGame, .isTool = true},
        {.id = "FlowDesigner", .label = "Tool", .create = CreateGame, .isTool = true},
    };
    auto& options = GetLaunchOptions();
    auto mode = LaunchMode::Cancelled;
    auto launch = [&](std::initializer_list<const char*> args) {
        options.arguments = {args.begin(), args.size()};
        lastSelected = -1;
        auto app = CreateLauncherApplication(games, mode);
        options.arguments = {};
        return app;
    };
    auto direct = [&](std::initializer_list<const char*> args, ExpectedUI expected) {
        auto app = launch(args);
        CHECK(app && mode == LaunchMode::RunOnce && lastSelected == -1);
        CheckGear(*app, expected);
    };
    // 実際の StarRelay を一覧と --game の両方から生成する。後半の編集テストは専用の Game を使う。
    auto entries = std::to_array(games);
    entries[1].create = []() -> std::unique_ptr<Application> {
        return std::make_unique<game_entry::StarRelay::Application>();
    };
    auto relay = [&](std::initializer_list<const char*> args) {
        selection = {.row = 1};
        lastSelected = -1;
        options.arguments = {args.begin(), args.size()};
        auto app = CreateLauncherApplication(entries, mode);
        options.arguments = {};
        CHECK(dynamic_cast<game_entry::StarRelay::Application*>(app.get()));
        CHECK(mode == (args.size() ? LaunchMode::RunOnce : LaunchMode::ReturnToLauncher));
        CHECK(args.size() ? lastSelected == -1 : lastSelected >= 0);
        CHECK(kit::gear::ImGuiSystem::Get(*app));
        CHECK(app->GetAssetManager()->SplitPath(Mount::Definitions).first != Mount::Definitions);
    };
    relay({});
    relay({"--game", "StarRelay"});

    // Gear 以外の初期化処理でも同じ起動経路を使える。
    entries[0].setup = [](Application& app, std::string stage, std::string phase) {
        CHECK(stage.empty() && phase.empty());
        app.SetDeveloperMode(true);
    };
    selection = {.row = 0};
    auto alternative = CreateLauncherApplication(entries, mode);
    CHECK(alternative && alternative->IsDeveloperMode() && kit::gear::ImGuiSystem::Get(*alternative));

    direct({"--game=OniTaiji"}, ExpectedUI::Full);
    direct({"--game", "StarRelayRaw"}, ExpectedUI::Debug);
    direct({"--game", "AssetDesigner"}, ExpectedUI::Debug);
    direct({"--game", "FlowDesigner"}, ExpectedUI::Debug);
    CHECK(launcher::AssetLaunch::Current().logical.empty());
    CHECK(!launch({"--game"}));
    CHECK(!launch({"--game="}));

    auto window = [&](int row, ExpectedUI expected) {
        selection = {.row = row};
        auto app = launch({});
        CHECK(app && mode == LaunchMode::ReturnToLauncher);
        CHECK(app->UsesDesktopWindow() == games[row].isTool);
        CheckGear(*app, expected);
    };
    window(0, ExpectedUI::Full);
    window(1, ExpectedUI::Debug);
    window(3, ExpectedUI::Debug);
    window(4, ExpectedUI::Debug);
    CHECK(lastSelected == 1);

    namespace fs = std::filesystem;
    const auto cwd = fs::current_path();
    const auto root = fs::temp_directory_path() / ("Launcher_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto project = root / "Game/OniTaiji";
    const auto studio = project / "KitGear";
    fs::create_directories(studio);
    fs::current_path(root);
    auto start = [](std::unique_ptr<Application> app, bool developer, const char* expected) {
        CHECK(app);
        auto& game = dynamic_cast<Game&>(*app);
        game.SetDeveloperMode(developer);
        game.InitGame();
        CHECK(game.GetGameFlow().CurrentRegisteredID() == expected);
        game.ShutdownGame();
    };
    auto edit = [&](std::string logical, bool developer, const char* expected) {
        options.nextGame = "OniTaiji";
        launcher::AssetLaunch::Current() = {fs::absolute("Game/OniTaiji"), logical};
        auto app = launch({});
        CHECK(app && lastSelected == -1 && options.nextGame.empty());
        CHECK(launcher::AssetLaunch::Current().game.empty());
        start(std::move(app), developer, expected);
    };
    const auto layout = "Definitions/Scenes/Run/Layout.json";
    // 同じ ID でも登録元が Sandbox なら Game 側の古いファイルを使わない。
    {
        auto sandbox = std::to_array(games);
        sandbox[0].sandbox = true;
        sandbox[1].sandbox = true;
        const auto folder = root / "Sandbox/OniTaiji";
        fs::create_directories(folder / "KitGear/Scenes/Run");
        std::ofstream(game_entry::ProjectData(folder).Resolve(layout)) << "{}";
        selection = {.row = 0};
        auto fromList = CreateLauncherApplication(sandbox, mode);
        CHECK(fromList && fromList->GetAssetManager()->ResolvePath(Mount::Definitions, {}) == "Sandbox/OniTaiji/KitGear");
        options.nextGame = "OniTaiji";
        launcher::AssetLaunch::Current() = {project, layout};
        start(CreateLauncherApplication(sandbox, mode), true, "Title");
        options.nextGame = "OniTaiji";
        launcher::AssetLaunch::Current() = {folder, layout};
        start(CreateLauncherApplication(sandbox, mode), true, "Run");
        options.nextGame = "StarRelay";
        auto kitOnly = CreateLauncherApplication(sandbox, mode);
        CHECK(kitOnly && kit::ProjectPaths::Base(*kitOnly->GetAssetManager()) == "Sandbox/StarRelay");
        CHECK(kitOnly->GetAssetManager()->SplitPath(Mount::Definitions).first != Mount::Definitions);
        CHECK(!fs::exists(root / "Sandbox/StarRelay/KitGear"));
    }
    start(launch({"--game", "OniTaiji"}), false, "Title");
    CHECK(fs::is_empty(studio));
    fs::create_directories(studio / "Scenes/Run");
    std::ofstream(game_entry::ProjectData(project).Resolve(layout)) << "{}";
    options.nextGame = "FlowDesigner";
    launcher::AssetLaunch::Current() = {project, "Definitions/GameFlow.json"};
    CHECK(launch({}) && options.nextGame.empty());
    CHECK(launcher::AssetLaunch::Current().logical == "Definitions/GameFlow.json");
    options.nextGame = "OniTaiji";
    launcher::AssetLaunch::Current() = {root / "Sandbox/OniTaiji", layout};
    auto mismatch = launch({});
    CHECK(mismatch && launcher::AssetLaunch::Current().game.empty());
    start(std::move(mismatch), true, "Title");
    const auto stale = root / "Game/StarRelay/KitGear";
    fs::create_directories(stale);
    std::ofstream(stale / "GameFlow.json") << "broken";
    std::ofstream(stale / "Settings.json") << "broken";
    start(launch({"--game", "StarRelay"}), true, "Title");
    options.nextGame = "StarRelay";
    launcher::AssetLaunch::Current() = {root / "Game/StarRelay", layout};
    auto plain = launch({});
    CHECK(plain && kit::gear::ImGuiSystem::Get(*plain) && launcher::AssetLaunch::Current().game.empty());
    CHECK(!kit::DefinitionPaths(*plain->GetAssetManager()).Enabled());
    CHECK(kit::ProjectPaths::Base(*plain->GetAssetManager()) == "Game/StarRelay");
    start(std::move(plain), true, "Title");
    CHECK(!fs::exists(stale / "Scenes"));
    options.nextGame = "OniTaiji";
    launcher::AssetLaunch::Current() = {project, layout};
    CHECK(!launch({"--game"}) && options.nextGame.empty());
    CHECK(launcher::AssetLaunch::Current().game.empty());
    edit(layout, false, "Title");
    edit("Definitions/Other/Run/Layout.json", true, "Title");
    edit(layout, true, "Run");
    CHECK(!fs::exists(studio / "Scenes/Unvisited") && !fs::exists(studio / "Invalid"));
    CHECK((kit::SceneCatalog(game_entry::ProjectData(project), {"Title","Run","Unvisited","../Invalid"}).ids ==
           std::vector<std::string>{"Run", "Title", "Unvisited"}));
    CHECK(fs::file_size(game_entry::ProjectData(project).Resolve(layout)) == 2);
    edit("Definitions/Scenes/Unvisited/Layout.json", true, "Title");
    fs::create_directories(studio / "Scenes/Unknown");
    std::ofstream(studio / "Scenes/Unknown/Layout.json") << "{}";
    edit("Definitions/Scenes/Unknown/Layout.json", true, "Title");
    std::ofstream(studio / "Scenes/Run/Phases.json")
        << R"({"initial":"Day","phases":{"Day":{"type":"Gameplay"},"Night":{"type":"Gameplay"}}})";
    auto play = [&](bool developer, const char* expected)
    {
        options.nextGame = "OniTaiji";
        const auto logical = "Definitions/Scenes/Run/Phases.json";
        launcher::AssetLaunch::Current() = {project, logical, "Night"};
        auto app = launch({"--game", "FlowDesigner"});
        CHECK(app && options.nextGame == "FlowDesigner");
        auto& game = dynamic_cast<Game&>(*app);
        game.SetDeveloperMode(developer);
        game.InitGame();
        auto& flow = game.GetGameFlow();
        CHECK(flow.CurrentRegisteredID() == expected);
        auto history = launcher::AssetLaunch::Current().phaseHistory;
        CHECK(bool(history) == developer);
        if (flow.CurrentRegisteredID() == "Run")
        {
            CHECK(flow.CurrentScene()->Phases().Current() == "Night");
            flow.Update(2.f);
            CHECK(!game.GetUIStack()->IsGamePaused());
            const auto sourceLine = __LINE__ + 1;
            flow.EmitSignal("Scenario.Finished", {{"eventID", "TraceTest"}});
            flow.GetEventBus().Dispatch();
            CHECK(history == flow.WatchPhases() && !history->Records().empty());
            const auto& last = history->Records().back();
            CHECK(last.scene == "Run" && last.decision.state.phase == "Night");
            CHECK(last.event.name == "Scenario.Finished");
            CHECK(last.location.line() == sourceLine);
            CHECK(std::filesystem::path(last.location.file_name()).filename() == "LaunchModeTests.cpp");
            CHECK(kit::gear::ImGuiSystem::Get(game)->CanEditScenes());
            CHECK(!last.event.scenario);

            // 同じイベントを発行する選択肢でも、決定した位置を遅延配送後まで保持する。
            const auto scenario = kit::ParseScenario(R"({"eventID":"Talk","start":"ask","nodes":[
                {"id":"ask","text":"Choose","choices":[{"text":"A","event":"Test.Done"},
                {"text":"B","event":"Test.Done"}]}]})");
            auto& bus = flow.GetEventBus();
            bus.Registry().Register({"Test.Done"});
            kit::ScenarioPlayer::OnEnd deferred;
            const auto first = history->Records().size();
            {
                kit::ScenarioPlayer player;
                player.Play(bus, [](const auto&, auto decide) { decide(1); }, scenario, {}, {}, {},
                            [&](auto finish) { deferred = std::move(finish); });
            }
            CHECK(deferred);
            deferred();
            bus.Dispatch();
            const auto& records = history->Records();
            CHECK(records.size() == first + 4);
            CHECK(records[first].event.scenario->lineID == "ask");
            CHECK(records[first + 1].event.scenario->eventID == "Talk");
            CHECK(records[first + 2].event.name == "Scenario.Finished");
            const auto& emitted = records.back();
            CHECK(emitted.event.name == "Test.Done" && emitted.event.payload.empty());
            CHECK(emitted.event.scenario && emitted.event.scenario == records[first + 2].event.scenario);
            CHECK(emitted.event.scenario->selection->index == 1 && emitted.event.scenario->selection->choice == "B");
            CHECK(std::filesystem::path(emitted.location.file_name()).filename() == "ScenarioPlayer.cpp");
        }
        game.ShutdownGame();
        app.reset();
        auto designer = launch({"--game", "FlowDesigner"});
        CHECK(designer && options.nextGame.empty());
        const auto back = std::exchange(launcher::AssetLaunch::Current(), {});
        CHECK(back.game == project && back.logical == logical && back.phase == "Night");
        CHECK(back.phaseHistory == history);
        CHECK(back.playableProjects.size() == 1 && back.playableProjects.front() == "Game/OniTaiji");
    };
    // Shift + F10 からの通常起動時も履歴とジャンプ先を次の Designer へ渡す。
    {
        CHECK(SDL_Init(SDL_INIT_EVENTS));
        auto app = launch({"--game", "OniTaiji"});
        auto& game = dynamic_cast<Game&>(*app);
        game.SetDeveloperMode(true);
        game.InitGame();
        auto history = game.GetGameFlow().WatchPhases();
        launcher::OpenPhaseDesigner(game, {kit::gear::PhaseJump::Target::Progress, "QuestCount"}, history);
        CHECK(SDL_HasEvent(SDL_EVENT_QUIT) && options.nextGame == "FlowDesigner");
        game.ShutdownGame();
        app.reset();
        auto designer = launch({"--game", "OniTaiji"});
        const auto back = std::exchange(launcher::AssetLaunch::Current(), {});
        CHECK(designer && back.phaseHistory == history && back.phaseJump);
        CHECK(back.phaseJump->name == "QuestCount" && fs::equivalent(back.game, project));
        SDL_QuitSubSystem(SDL_INIT_EVENTS);
    }
    play(false, "Title");
    play(true, "Run");
    kit::FlowDocument definition;
    definition.initial = "Unvisited";
    definition.scenes["Unvisited"] = {};
    kit::SaveFlow(kit::DefinitionPaths(project, {studio, {}}), definition, nullptr);
    edit(layout, true, "Unvisited");
    play(true, "Unvisited");
    auto original = definition;
    definition.scenes["Run"] = {};
    kit::SaveFlow(kit::DefinitionPaths(project, {studio, {}}), definition, &original);
    edit(layout, true, "Run");
    play(true, "Run");
    start(launch({"--game", "OniTaiji"}), true, "Unvisited");
    // 保存時には未確定の作品イベントも、起動時には登録が必要。
    original = definition;
    definition.scenes.at("Run").routes.push_back({{"Example.Unknown"}, "Unvisited"});
    kit::SaveFlow(game_entry::ProjectData(project), definition, &original);
    auto invalid = launch({"--game", "OniTaiji"});
    CHECK(invalid);
    auto& game = dynamic_cast<Game&>(*invalid);
    bool rejected = false;
    try { game.InitGame(); }
    catch (const kit::StartupError& error)
    {
        rejected = error.stage.ends_with("GameFlow.json") && std::string(error.what()).find("Example.Unknown") != std::string::npos;
    }
    CHECK(rejected && !game.GetGameFlow().CurrentScene());
    // マウントの失敗は工程と作品を付けて起動境界の呼び出し元へ届ける。
    std::ofstream(game_entry::SettingsFile(project)) << "broken";
    std::string failure;
    try { launch({"--game", "OniTaiji"}); }
    catch (const std::exception& error) { failure = error.what(); }
    CHECK(failure.find("Game/OniTaiji") != std::string::npos && failure.find("Mounts") != std::string::npos);
    fs::current_path(cwd);
    fs::remove_all(root);
    window(1, ExpectedUI::Debug);

    selection = {};
    CHECK(!launch({}) && mode == LaunchMode::Cancelled && lastSelected == 1);
    CHECK(!launch({"--game=ScenarioDesigner"}) && mode == LaunchMode::Cancelled && lastSelected == 1);
    CHECK(!launch({"--game", "Missing"}) && mode == LaunchMode::Cancelled && lastSelected == 1);
}
}
