#include "TestSupport.h"
#include "../../Game/StarRelay/Entry.h"
#include "Launcher/Launcher.h"
#include "Launcher/SettingsFile.h"
#include "Launcher/ToolSession.h"
#include "Launcher/LauncherWindow.h"
#include "Launcher/SceneSetup.h"
#include "Launcher/AssetLaunch.h"
#include "KitCore/GameApplication.h"
#include "Asset/AssetManager.h"
#include <array>
#include <chrono>
#include <fstream>

namespace
{
enum class ExpectedUI { Debug, Full };
toy::launcher::LaunchRequest selection;
int lastSelected = -1;
size_t expectedTools = 2;

struct Game : toy::kit::GameApplication
{
    explicit Game(decltype(toy::kit::ProjectPaths::Mount)& mount = toy::kit::ProjectPaths::Mount)
        : GameApplication("Example", {}, mount) {}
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

void CheckGear(toy::Application& app, ExpectedUI expected)
{
    auto* ui = toy::kit::gear::ImGuiSystem::Get(app);
    CHECK(ui);
    // 作品のビルド選択や実ファイルに依存せず、管理対象のプロジェクトを模擬する。
    app.GetAssetManager()->Mount(toy::Mount::KitGear, std::filesystem::current_path());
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
    CHECK(tools.size() == expectedTools);
    if (!tools.empty()) CHECK(tools[0].id == "AssetDesigner");
    if (tools.size() > 1) CHECK(tools[1].id == "FlowDesigner");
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
            return std::make_unique<Game>(kit::GearPaths::Mount);
        }, .setup = launcher::SetupGame, .mount = kit::GearPaths::Mount},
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
        CHECK(app->GetAssetManager()->SplitPath(Mount::KitGear).first != Mount::KitGear);
    };
    relay({});
    relay({"--game", "StarRelay"});

    // Gear 以外の初期化処理でも同じ起動経路を使える。
    entries[0].setup = [](Application& app, std::string stage) {
        CHECK(stage.empty());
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
    fs::create_directories(root / "ToyLib/Settings");
    std::ofstream(root / "ToyLib/Settings/Test.json") << "{}";
    std::ofstream(studio / "GameFlow.json") << "{}";
    const auto path = launcher::PathArgument(root);
    options.toolProcess = true;
    CHECK(launch({"--tool=FlowDesigner", "--tool-root", path.c_str(),
                  "--project", "Game/OniTaiji", "--asset", "KitGear/GameFlow.json"}));
    CHECK(fs::equivalent(fs::current_path(), root));
    CHECK(launcher::AssetLaunch::Current().logical == "KitGear/GameFlow.json");
    CHECK(!launch({"--tool=FlowDesigner", "--project", "Game/OniTaiji", "--asset", "KitGear/../Entry.h"}));
    CHECK(!launch({"--tool=FlowDesigner", "--tool-root", "."}));
    options.toolProcess = false;
    fs::remove(studio / "GameFlow.json");

    launcher::SettingsFile settings{"Test.json"};
    launcher::LoadSettingsFile(settings);
    CHECK(settings.loaded);
    auto staleSettings = settings;
    settings.data["n"] = 1;
    CHECK(launcher::SaveSettingsFile(settings));
    staleSettings.data["n"] = 2;
    staleSettings.dirty = true;
    CHECK(!launcher::SaveSettingsFile(staleSettings));
    CHECK(staleSettings.dirty && staleSettings.data["n"] == 2);
    launcher::LoadSettingsFile(staleSettings);
    CHECK(staleSettings.data["n"] == 1);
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
    const auto layout = "KitGear/Scenes/Run/Layout.json";
    // 同じ ID でも登録元が Sandbox なら Game 側の古いファイルを使わない。
    {
        auto sandbox = std::to_array(games);
        sandbox[0].sandbox = true;
        sandbox[1].sandbox = true;
        const auto folder = root / "Sandbox/OniTaiji";
        fs::create_directories(folder / "KitGear/Scenes/Run");
        std::ofstream(folder / layout) << "{}";
        selection = {.row = 0};
        auto fromList = CreateLauncherApplication(sandbox, mode);
        CHECK(fromList && fromList->GetAssetManager()->ResolvePath(Mount::KitGear, {}) == "Sandbox/OniTaiji/KitGear");
        options.nextGame = "OniTaiji";
        launcher::AssetLaunch::Current() = {project, layout};
        start(CreateLauncherApplication(sandbox, mode), true, "Title");
        options.nextGame = "OniTaiji";
        launcher::AssetLaunch::Current() = {folder, layout};
        start(CreateLauncherApplication(sandbox, mode), true, "Run");
        options.nextGame = "StarRelay";
        auto kitOnly = CreateLauncherApplication(sandbox, mode);
        CHECK(kitOnly && kit::ProjectPaths::Base(*kitOnly->GetAssetManager()) == "Sandbox/StarRelay");
        CHECK(kitOnly->GetAssetManager()->SplitPath(Mount::KitGear).first != Mount::KitGear);
        CHECK(!fs::exists(root / "Sandbox/StarRelay/KitGear"));
    }
    start(launch({"--game", "OniTaiji"}), false, "Title");
    CHECK(fs::is_empty(studio));
    fs::create_directories(studio / "Scenes/Run");
    std::ofstream(project / layout) << "{}";
    options.nextGame = "FlowDesigner";
    launcher::AssetLaunch::Current() = {project, "KitGear/GameFlow.json"};
    CHECK(launch({}) && options.nextGame.empty());
    CHECK(launcher::AssetLaunch::Current().logical == "KitGear/GameFlow.json");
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
    CHECK(!kit::GearPaths::IsManaged(*plain->GetAssetManager()));
    CHECK(kit::ProjectPaths::Base(*plain->GetAssetManager()) == "Game/StarRelay");
    start(std::move(plain), true, "Title");
    CHECK(!fs::exists(stale / "Scenes"));
    options.nextGame = "OniTaiji";
    launcher::AssetLaunch::Current() = {project, layout};
    CHECK(!launch({"--game"}) && options.nextGame.empty());
    CHECK(launcher::AssetLaunch::Current().game.empty());
    edit(layout, false, "Title");
    edit("KitGear/Other/Run/Layout.json", true, "Title");
    edit(layout, true, "Run");
    CHECK(fs::is_directory(studio / "Scenes/Unvisited") && !fs::exists(studio / "Invalid"));
    CHECK(fs::file_size(project / layout) == 2);
    edit("KitGear/Scenes/Unvisited/Layout.json", true, "Title");
    fs::create_directories(studio / "Scenes/Unknown");
    std::ofstream(studio / "Scenes/Unknown/Layout.json") << "{}";
    edit("KitGear/Scenes/Unknown/Layout.json", true, "Title");
    kit::FlowDocument definition;
    definition.initial = "Unvisited";
    definition.scenes["Unvisited"] = {};
    kit::SaveFlow(studio / "GameFlow.json", definition, nullptr);
    edit(layout, true, "Unvisited");
    auto original = definition;
    definition.scenes["Run"] = {};
    kit::SaveFlow(studio / "GameFlow.json", definition, &original);
    edit(layout, true, "Run");
    start(launch({"--game", "OniTaiji"}), true, "Unvisited");
    fs::current_path(cwd);
    fs::remove_all(root);
    window(1, ExpectedUI::Debug);

    CHECK(launch({"--tool", "FlowDesigner", "--tool-backend", "VK"}) && mode == LaunchMode::RunTool);
    CHECK(!launch({"--tool", "OniTaiji"}));
    CHECK(!launch({"--tool"}));
    CHECK(!launch({"--tool=Missing"}));
    CHECK(!launch({"--tool=FlowDesigner", "--tool=FlowDesigner"}));
    CHECK(!launch({"--tool=FlowDesigner", "--game=OniTaiji"}));
    CHECK(!launch({"--tool=FlowDesigner", "--tool-backend=invalid"}));
    mode = LaunchMode::Cancelled;
    selection = {};
    CHECK(!launch({}) && mode == LaunchMode::Cancelled && lastSelected == 1);
    for (expectedTools = 0; expectedTools < 2; ++expectedTools)
        CHECK(!CreateLauncherApplication(std::span(games).first(3 + expectedTools), mode));
    CHECK(!launch({"--game=ScenarioDesigner"}) && mode == LaunchMode::Cancelled && lastSelected == 1);
    CHECK(!launch({"--game", "Missing"}) && mode == LaunchMode::Cancelled && lastSelected == 1);
}
}
