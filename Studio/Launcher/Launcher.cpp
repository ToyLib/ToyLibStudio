#include "KitStudio/AssetLaunch.h"
#include "Launcher/Launcher.h"
#include "Utils/Log.h"
#include "KitStudio/StudioPaths.h"
#include "LauncherWindow.h"
#include "GearDebug/DebugMonitor.h"
#include "GearEditor/SceneViewer.h"
#include "Render/RenderBackendState.h"
#include "Utils/JsonHelper.h"

#include <iostream>
#include <string>
#include <vector>

namespace toy
{
namespace
{

// ランチャーでもゲームと同じ上書き設定を反映して描画 API を選ぶ。
RenderBackendType ReadPreferredBackend()
{
    nlohmann::json settings;
    std::string backend;
    if (JsonHelper::LoadWithUserOverride("ToyLib/Settings/Application_Settings.json",
                                         "Game/Settings/System/Application_Settings.json",
                                         settings, /*createUserFile=*/false))
    {
        JsonHelper::GetString(settings, "renderer_backend", backend);
    }
    return ParseRenderBackend(backend);
}

const GameRegistration* FindGame(std::span<const GameRegistration> games, std::string_view id)
{
    for (const auto& game : games)
    {
        if (game.id == id)
        {
            return &game;
        }
    }

    std::cerr << "[Launch] Unknown game: " << id << "\n[Launch] Available:";
    for (const auto& game : games)
    {
        std::cerr << ' ' << game.id;
    }
    std::cerr << '\n';
    return nullptr;
}

const GameRegistration* SelectGame(std::span<const GameRegistration> games,
                                   const GameRegistration* initialGame, bool& cancelled,
                                   const char* title, GameBadge badge, RenderBackendType& backend)
{
    // ゲーム、ツールの順に並べる
    std::vector<const GameRegistration*> rows;
    std::vector<launcher::LaunchRow> labels;
    std::vector<launcher::LaunchRow> tools;
    int selected = 0;
    for (const auto& game : games)
    {
        if (game.isTool)
        {
            continue;
        }
        if (&game == initialGame)
        {
            selected = static_cast<int>(rows.size());
        }
        rows.push_back(&game);
        labels.push_back({game.id, game.label.data(), badge ? badge(game.id) : nullptr, false, game.frameworkBadge, game.sandbox, game.vulkanOnly});
    }
    for (const auto& game : games)
    {
        if (game.isTool)
        {
            rows.push_back(&game);
            tools.push_back({game.id, game.label.data(), nullptr, game.separatorBefore});
        }
    }

    const auto request = launcher::RunLauncherWindow(labels, tools, selected, cancelled, title);
    backend = request.backend;
    return request.row < 0 ? nullptr : rows[request.row];
}

std::unique_ptr<Application> CreateGameApplication(
    const GameRegistration& game, RenderBackendType requested = RenderBackendType::Unknown)
{
    // 前のゲームで決まった値が残るので、起動のたびに設定ファイルから読み直す
    RenderBackendState::Get().Set(game.ResolveBackend(ReadPreferredBackend(), requested));
    auto app = game.create();
    if (app && !game.isTool)
    {
        // Entry.h の所属先を使い、以前のビルドで残った同名フォルダは参照しない。
        kit::StudioPaths::MountProject(*app->GetAssetManager(), game.ProjectDirectory());
    }
    if (app)
    {
        DebugMonitor::Attach(*app);
        if (!game.isTool)
        {
            kit::SceneViewer::Attach(*app);
        }
    }
    return app;
}

} // namespace

std::unique_ptr<Application> CreateLauncherApplication(
    std::span<const GameRegistration> games, LaunchMode& mode, const char* title, GameBadge badge)
{
    if (games.empty())
    {
        toy::LogError("[Launch] No games are registered");
        return nullptr;
    }

    auto& options = GetLaunchOptions();
    if (!options.nextGame.empty())
    {
        auto* next = FindGame(games, options.nextGame);
        options.nextGame.clear();
        if (next)
        {
            mode = options.game.empty() ? LaunchMode::ReturnToLauncher : LaunchMode::RunOnce;
            return CreateGameApplication(*next);
        }
    }
    kit::AssetLaunch::Current() = {};

    // 名前が見つからないときは、起動画面から選べるようにする
    const std::string& requested = GetLaunchOptions().game;
    if (!requested.empty())
    {
        if (const GameRegistration* game = FindGame(games, requested))
        {
            mode = LaunchMode::RunOnce;
            return CreateGameApplication(*game);
        }
    }

    static const GameRegistration* lastGame = nullptr;
    bool cancelled = false;
    RenderBackendType backend = RenderBackendType::Unknown;
    const GameRegistration* choice = SelectGame(games, lastGame, cancelled, title, badge, backend);
    if (cancelled)
    {
        mode = LaunchMode::Cancelled;
    }
    if (!choice)
    {
        return nullptr;
    }

    // ツールから戻ったときは、前に選んだゲームを保つ
    if (!choice->isTool)
    {
        lastGame = choice;
    }
    mode = LaunchMode::ReturnToLauncher;
    return CreateGameApplication(*choice, backend);
}

} // namespace toy
