#include "TestSupport.h"
#include "Launcher/Launcher.h"
#include "Launcher/LauncherWindow.h"

namespace
{
int selections = 0;

std::unique_ptr<toy::Application> CreateFirst()
{
    throw std::runtime_error("Unexpected selection of First");
}

std::unique_ptr<toy::Application> CreateSecond()
{
    return std::make_unique<toy::Application>();
}
}

// 実ウィンドウの代わりに、初回は 2 番目の作品を選び、戻ったら閉じる。
namespace toy::launcher
{
LaunchRequest RunLauncherWindow(std::span<const LaunchRow> games, std::span<const LaunchRow> tools,
                                int selected, bool& cancelled, const char*)
{
    CHECK(games.size() == 2 && games[1].id == "Second");
    CHECK(tools.empty());
    ++selections;
    if (selections == 1)
    {
        return {.row = 1};
    }
    CHECK(selected == 1);
    cancelled = true;
    return {};
}
}

namespace tests
{
void RunLaunchModeTests()
{
    using namespace toy;
    static const GameRegistration games[] = {
        {.id = "First", .label = "First", .create = CreateFirst},
        {.id = "Second", .label = "Second", .create = CreateSecond},
    };
    auto& options = GetLaunchOptions();
    auto mode = LaunchMode::Cancelled;

    options.game = "Second";
    CHECK(CreateLauncherApplication(games, mode));
    CHECK(mode == LaunchMode::RunOnce && selections == 0);

    options.game.clear();
    CHECK(CreateLauncherApplication(games, mode));
    CHECK(mode == LaunchMode::ReturnToLauncher && selections == 1);
    CHECK(!CreateLauncherApplication(games, mode));
    CHECK(mode == LaunchMode::Cancelled && selections == 2);

    options.game = "Missing";
    mode = LaunchMode::RunOnce;
    CHECK(!CreateLauncherApplication(games, mode));
    CHECK(mode == LaunchMode::Cancelled && selections == 3);
    options.game.clear();
}
}
