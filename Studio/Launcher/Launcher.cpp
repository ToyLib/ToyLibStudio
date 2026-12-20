#include "Launcher/AssetLaunch.h"
#include "Launcher/Launcher.h"
#include "Utils/Log.h"
#include "KitStudio/StudioPaths.h"
#include "LauncherWindow.h"
#include "GearDebug/DebugMonitor.h"
#include "Launcher/SceneSetup.h"
#include "Render/RenderBackendState.h"
#include "Utils/JsonHelper.h"

#include <iostream>
#include <string>
#include <vector>
#include <utility>

namespace toy
{
namespace
{

using launcher::GearMode;

struct CommandLine
{
    std::string_view game;
    GearMode gear { GearMode::Default };
};

// IDE が追加する引数は無視する。指定の誤りで意図しない開発機能を起動しない。
std::optional<CommandLine> ParseCommandLine(std::span<const char* const> args)
{
    CommandLine result;
    for (size_t i = 0; i < args.size(); ++i)
    {
        const std::string_view arg = args[i];
        const auto split = arg.find('=');
        const auto key = arg.substr(0, split);
        if (key != "--game" && key != "--gear")
        {
            continue;
        }
        std::string_view value;
        if (split != std::string_view::npos)
        {
            value = arg.substr(split + 1);
        }
        else if (i + 1 < args.size())
        {
            value = args[++i];
        }
        if (value.empty() || value.starts_with("--"))
        {
            std::cerr << "[Launch] " << key << " requires a value\n";
            return std::nullopt;
        }
        if (key == "--game")
        {
            result.game = value;
        }
        else if (value == "none")
        {
            result.gear = GearMode::Off;
        }
        else if (value == "debug")
        {
            result.gear = GearMode::Debug;
        }
        else if (value == "full")
        {
            result.gear = GearMode::Full;
        }
        else
        {
            std::cerr << "[Launch] --gear expects none, debug or full\n";
            return std::nullopt;
        }
    }
    if (result.game.empty() && result.gear != GearMode::Default)
    {
        std::cerr << "[Launch] --gear requires --game <ID>\n";
        return std::nullopt;
    }
    return result;
}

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
                                   const char* title, GameBadge badge, launcher::LaunchRequest& request)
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

    request = launcher::RunLauncherWindow(labels, tools, selected, cancelled, title);
    return request.row < 0 ? nullptr : rows[request.row];
}

std::unique_ptr<Application> CreateGameApplication(
    const GameRegistration& game, GearMode requested, RenderBackendType backend = RenderBackendType::Unknown,
    std::string stage = {})
{
    // 前のゲームで決まった値が残るので、起動のたびに設定ファイルから読み直す
    RenderBackendState::Get().Set(game.ResolveBackend(ReadPreferredBackend(), backend));
    auto app = game.create();
    if (!app)
    {
        return nullptr;
    }
    if (!game.isTool)
    {
        // Entry.h の所属先を使い、以前のビルドで残った同名フォルダは参照しない。
        kit::StudioPaths::MountProject(*app->GetAssetManager(), game.ProjectDirectory());
    }

    // Designer は画面表示に UI が必須。ゲーム用の指定は適用しない。
    const auto gear = game.isTool ? GearMode::Debug : launcher::ResolveGear(game.id, requested);
    if (gear == GearMode::Debug || gear == GearMode::Full)
    {
        kit::gear::DebugMonitor::Attach(*app);
    }
    if (gear == GearMode::Full)
    {
        if (auto* gameApp = dynamic_cast<kit::GameApplication*>(app.get()))
        {
            launcher::AttachSceneEditor(*gameApp, std::move(stage));
        }
    }
    return app;
}

} // namespace

std::unique_ptr<Application> CreateLauncherApplication(
    std::span<const GameRegistration> games, LaunchMode& mode, const char* title, GameBadge badge)
{
    auto& options = GetLaunchOptions();
    const auto nextGame = std::exchange(options.nextGame, {});
    auto asset = std::exchange(launcher::AssetLaunch::Current(), {});
    if (games.empty())
    {
        toy::LogError("[Launch] No games are registered");
        return nullptr;
    }

    const auto command = ParseCommandLine(options.arguments);
    if (!command)
    {
        return nullptr;
    }
    if (!nextGame.empty())
    {
        if (auto* next = FindGame(games, nextGame))
        {
            mode = command->game.empty() ? LaunchMode::ReturnToLauncher : LaunchMode::RunOnce;
            if (next->isTool)
            {
                launcher::AssetLaunch::Current() = std::move(asset);
            }
            else if (!asset.game.empty() && std::filesystem::absolute(asset.game).lexically_normal() ==
                     std::filesystem::absolute(next->ProjectDirectory()).lexically_normal())
            {
                const auto id = asset.logical.parent_path().filename().string();
                if (kit::StudioPaths::ValidId(id) && asset.logical == kit::StudioPaths::Scene(id) / "Layout.json")
                {
                    return CreateGameApplication(*next, GearMode::Full, RenderBackendType::Unknown, id);
                }
            }
            return CreateGameApplication(*next, GearMode::Default);
        }
    }

    // 名前が見つからないときは、起動画面から選べるようにする
    if (!command->game.empty())
    {
        if (const GameRegistration* game = FindGame(games, command->game))
        {
            mode = LaunchMode::RunOnce;
            return CreateGameApplication(*game, command->gear);
        }
    }

    static const GameRegistration* lastGame = nullptr;
    bool cancelled = false;
    launcher::LaunchRequest request;
    const GameRegistration* choice = SelectGame(games, lastGame, cancelled, title, badge, request);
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
    return CreateGameApplication(*choice, request.gear, request.backend);
}

} // namespace toy
