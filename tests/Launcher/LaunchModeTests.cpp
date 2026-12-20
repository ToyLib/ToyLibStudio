#include "TestSupport.h"
#include "Launcher/Launcher.h"
#include "Launcher/LauncherWindow.h"
#include "GearUI/ImGuiSystem.h"
#include "KitStudio/AssetLaunch.h"
#include "KitCore/GameApplication.h"
#include "Asset/AssetManager.h"

namespace
{
using toy::launcher::GearMode;
toy::launcher::LaunchRequest selection;
int lastSelected = -1;

std::unique_ptr<toy::Application> CreateGame()
{
    struct Game : toy::kit::GameApplication
    {
        Game() : GameApplication("Example") {}
        std::string ConfigureGame(toy::kit::GameFlow&) override { return {}; }
    };
    return std::make_unique<Game>();
}

void CheckGear(toy::Application& app, GearMode expected)
{
    auto* ui = toy::ImGuiSystem::Get(app);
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

    options.nextGame = "StarRelay";
    kit::AssetLaunch::Current() = {"Game/StarRelay", "Studio/Scenes/Run/Layout.json"};
    auto edit = launch({});
    CHECK(edit && lastSelected == -1 && options.nextGame.empty());
    CheckGear(*edit, GearMode::Full);
    window(1, GearMode::Default, GearMode::Off);
    CHECK(kit::AssetLaunch::Current().game.empty());

    selection = {};
    CHECK(!launch({}) && mode == LaunchMode::Cancelled && lastSelected == 1);
    CHECK(!launch({"--game", "Missing"}) && mode == LaunchMode::Cancelled && lastSelected == 1);
}
}
