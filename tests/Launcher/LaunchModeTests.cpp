#include "TestSupport.h"
#include "../../Game/StarRelay/Entry.h"
#include "Launcher/Launcher.h"
#include "Launcher/LauncherWindow.h"
#include "GearUI/ImGuiSystem.h"
#include "Launcher/AssetLaunch.h"
#include "KitCore/GameApplication.h"
#include "Asset/AssetManager.h"
#include <array>
#include <fstream>

namespace
{
using toy::launcher::GearMode;
toy::launcher::LaunchRequest selection;
int lastSelected = -1;

struct Game : toy::kit::GameApplication
{
    Game() : GameApplication("Example") {}
    using GameApplication::InitGame;
    using GameApplication::ShutdownGame;

    std::string ConfigureGame(toy::kit::GameFlow& flow) override
    {
        for (auto id : {"Title", "Run", "Unvisited", "../Invalid"})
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

void CheckGear(toy::Application& app, GearMode expected)
{
    auto* ui = toy::kit::gear::ImGuiSystem::Get(app);
    if (expected == GearMode::Off)
    {
        CHECK(!app.GetApplicationUI());
        return;
    }
    CHECK(ui);
    // 作品のビルド選択や実ファイルに依存せず、管理対象のプロジェクトを模擬する。
    app.GetAssetManager()->Mount(toy::Mount::Studio, std::filesystem::current_path());
    app.SetDeveloperMode(false);
    CHECK(!ui->CanEditScenes());
    app.SetDeveloperMode(true);
    CHECK(ui->CanEditScenes() == (expected == GearMode::Full));
}
}

// ウィンドウを開かずに、選択行と今回の Gear 指定を起動処理へ渡す。
namespace toy::launcher
{
LaunchRequest RunLauncherWindow(std::span<const LaunchRow> games, std::span<const LaunchRow> tools,
                                int selected, bool& cancelled, const char*)
{
    CHECK(games.size() == 3 && games[1].id == "StarRelay");
    CHECK(tools.size() == 1);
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
        {.id = "OniTaiji", .label = "Oni", .create = CreateGame},
        {.id = "StarRelay", .label = "Star", .create = CreateGame},
        {.id = "StarRelayRaw", .label = "Raw", .create = []() -> std::unique_ptr<Application> { return std::make_unique<Application>(); }},
        {.id = "Designer", .label = "Tool", .create = CreateGame, .isTool = true},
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
    auto direct = [&](std::initializer_list<const char*> args, GearMode expected) {
        auto app = launch(args);
        CHECK(app && mode == LaunchMode::RunOnce && lastSelected == -1);
        CheckGear(*app, expected);
    };
    // 実際の StarRelay を一覧と --game の両方から生成する。後半の編集テストは専用の Game を使う。
    auto entries = std::to_array(games);
    entries[1].create = []() -> std::unique_ptr<Application> {
        return std::make_unique<game_entry::StarRelay::Application>();
    };
    auto relay = [&](std::initializer_list<const char*> args, GearMode expected) {
        selection = {.row = 1};
        lastSelected = -1;
        options.arguments = {args.begin(), args.size()};
        auto app = CreateLauncherApplication(entries, mode);
        options.arguments = {};
        CHECK(dynamic_cast<game_entry::StarRelay::Application*>(app.get()));
        CHECK(mode == (args.size() ? LaunchMode::RunOnce : LaunchMode::ReturnToLauncher));
        CHECK(args.size() ? lastSelected == -1 : lastSelected >= 0);
        CheckGear(*app, expected);
    };
    relay({}, GearMode::Off);
    relay({"--game", "StarRelay"}, GearMode::Off);
    relay({"--game=StarRelay", "--gear=debug"}, GearMode::Debug);

    direct({"--game", "StarRelay"}, GearMode::Off);
    direct({"--game=OniTaiji"}, GearMode::Full);
    // Full でも GameFlow のない ToyLib アプリにはシーン編集を登録しない。
    direct({"--game", "StarRelayRaw"}, GearMode::Debug);
    direct({"--game", "StarRelayRaw", "--gear", "full"}, GearMode::Debug);
    direct({"--game", "StarRelay", "--gear", "debug"}, GearMode::Debug);
    direct({"--gear=full", "--game=StarRelay"}, GearMode::Full);
    direct({"--game", "OniTaiji", "--gear=none"}, GearMode::Off);
    direct({"--game", "Designer"}, GearMode::Debug);
    CHECK(!launch({"--game", "StarRelay", "--gear", "bad"}));
    CHECK(!launch({"--gear", "full"}));
    CHECK(!launch({"--game=StarRelay", "--gear"}));

    auto window = [&](int row, GearMode requested, GearMode expected) {
        selection = {.row = row, .gear = requested};
        auto app = launch({});
        CHECK(app && mode == LaunchMode::ReturnToLauncher);
        CheckGear(*app, expected);
    };
    window(0, GearMode::Default, GearMode::Full);
    window(1, GearMode::Debug, GearMode::Debug);
    window(1, GearMode::Full, GearMode::Full);
    window(1, GearMode::Default, GearMode::Off);
    CHECK(lastSelected == 1);
    window(3, GearMode::Off, GearMode::Debug);

    namespace fs = std::filesystem;
    const auto cwd = fs::current_path();
    const auto root = fs::temp_directory_path() / ("Launcher_" + std::to_string(SDL_GetTicksNS()));
    const auto project = root / "Game/StarRelay";
    const auto studio = project / "Studio";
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
        options.nextGame = "StarRelay";
        launcher::AssetLaunch::Current() = {fs::absolute("Game/StarRelay"), logical};
        auto app = launch({});
        CHECK(app && lastSelected == -1 && options.nextGame.empty());
        CHECK(launcher::AssetLaunch::Current().game.empty());
        start(std::move(app), developer, expected);
    };
    const auto layout = "Studio/Scenes/Run/Layout.json";
    start(launch({"--game", "StarRelay"}), true, "Title");
    start(launch({"--game", "StarRelay", "--gear", "debug"}), true, "Title");
    CHECK(fs::is_empty(studio));
    fs::create_directories(studio / "Scenes/Run");
    std::ofstream(project / layout) << "{}";
    options.nextGame = "Designer";
    launcher::AssetLaunch::Current() = {project, "Studio/GameFlow.json"};
    CHECK(launch({}) && options.nextGame.empty());
    CHECK(launcher::AssetLaunch::Current().logical == "Studio/GameFlow.json");
    options.nextGame = "StarRelay";
    launcher::AssetLaunch::Current() = {root / "Sandbox/StarRelay", layout};
    auto mismatch = launch({});
    CHECK(mismatch && !mismatch->GetApplicationUI() && launcher::AssetLaunch::Current().game.empty());
    options.nextGame = "StarRelay";
    launcher::AssetLaunch::Current() = {project, layout};
    CHECK(!launch({"--gear", "bad"}) && options.nextGame.empty());
    CHECK(launcher::AssetLaunch::Current().game.empty());
    edit(layout, false, "Title");
    edit("Studio/Other/Run/Layout.json", true, "Title");
    CHECK(!fs::exists(studio / "Scenes/Unvisited"));
    edit(layout, true, "Run");
    CHECK(fs::is_directory(studio / "Scenes/Unvisited") && !fs::exists(studio / "Invalid"));
    CHECK(fs::file_size(project / layout) == 2);
    edit("Studio/Scenes/Unvisited/Layout.json", true, "Title");
    fs::create_directories(studio / "Scenes/Unknown");
    std::ofstream(studio / "Scenes/Unknown/Layout.json") << "{}";
    edit("Studio/Scenes/Unknown/Layout.json", true, "Title");
    kit::FlowDefinition definition;
    definition.initial = "Unvisited";
    definition.scenes["Unvisited"] = {};
    definition.Save(studio / "GameFlow.json", nullptr);
    edit(layout, true, "Unvisited");
    auto original = definition;
    definition.scenes["Run"] = {};
    definition.Save(studio / "GameFlow.json", &original);
    edit(layout, true, "Run");
    start(launch({"--game", "StarRelay"}), true, "Unvisited");
    fs::current_path(cwd);
    fs::remove_all(root);
    window(1, GearMode::Default, GearMode::Off);

    selection = {};
    CHECK(!launch({}) && mode == LaunchMode::Cancelled && lastSelected == 1);
    CHECK(!launch({"--game", "Missing"}) && mode == LaunchMode::Cancelled && lastSelected == 1);
}
}
