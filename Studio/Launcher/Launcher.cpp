#include "Launcher/Launcher.h"
#include "Utils/Log.h"
#include "KitStudio/GearPaths.h"
#ifndef TOY_DISTRIBUTION
#include "GearDebug/DebugMonitor.h"
#include "LauncherWindow.h"
#include "../ToyLua/ToyPreview.h"
#endif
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

// IDE が追加する引数は無視する。
std::optional<std::string_view> ParseOption(std::span<const char* const> args, std::string_view option)
{
    std::string_view result;
    for (size_t i = 0; i < args.size(); ++i)
    {
        const std::string_view arg = args[i];
        const auto split = arg.find('=');
        const auto key = arg.substr(0, split);
        if (key != option)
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
        result = value;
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

bool UsesStudio(const GameRegistration& game)
{
    return !game.isTool && game.mount == kit::GearPaths::Mount;
}

#ifndef TOY_DISTRIBUTION
const GameRegistration* SelectGame(std::span<const GameRegistration> games,
                                   std::string_view initialGame, bool& cancelled,
                                   const char* title, launcher::LaunchRequest& request)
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
        if (game.id == initialGame)
        {
            selected = static_cast<int>(rows.size());
        }
        rows.push_back(&game);
        labels.push_back({game.id, game.label.data(), UsesStudio(game) ? "Gear" : nullptr,
                          false, game.frameworkBadge, game.sandbox, game.vulkanOnly});
    }
    for (const auto& game : games)
    {
        if (game.isTool)
        {
            rows.push_back(&game);
            tools.push_back({.id = game.id, .label = game.label.data(), .separatorBefore = game.separatorBefore, .external = !game.create});
        }
    }

    request = launcher::RunLauncherWindow(labels, tools, selected, cancelled, title);
    return request.row < 0 ? nullptr : rows[request.row];
}

#endif

std::unique_ptr<Application> CreateGameApplication(
    const GameRegistration& game, RenderBackendType backend = RenderBackendType::Unknown,
    std::filesystem::path project = {}, std::filesystem::path logical = {})
{
    // 前のゲームで決まった値が残るので、起動のたびに設定ファイルから読み直す
    RenderBackendState::Get().Set(game.ResolveBackend(ReadPreferredBackend(), backend));
    if (!game.create) return nullptr;
    auto app = game.create();
    if (!app) return nullptr;
    std::string stage;
    if (!game.isTool)
    {
        auto& assets = *app->GetAssetManager();
        const auto directory = game.ProjectDirectory();
        // Game と Sandbox で基点が変わる場合も、作品の登録と同じマウントを使う。
        if (kit::ProjectPaths::Base(assets) != directory)
        {
            game.mount(assets, directory);
        }
        // macOS の /var と /private/var のように同じ作品を指す別表記も受け付ける。
        std::error_code ec;
        if (UsesStudio(game) && game.setup && !project.empty() &&
            std::filesystem::equivalent(project, directory, ec))
        {
            const auto id = logical.parent_path().filename().string();
            if (kit::GearPaths::ValidId(id) && logical == kit::GearPaths::Scene(id) / "Layout.json")
            {
                stage = id;
            }
        }
    }

#ifndef TOY_DISTRIBUTION
    kit::gear::DebugMonitor::Attach(*app);
    if (game.setup)
    {
        game.setup(*app, std::move(stage));
    }
#endif
    return app;
}

} // namespace

std::unique_ptr<Application> CreateLauncherApplication(
    std::span<const GameRegistration> games, LaunchMode& mode, const char* title)
{
    auto& options = GetLaunchOptions();
    if (games.empty())
    {
        toy::LogError("[Launch] No games are registered");
        return nullptr;
    }

    const auto requested = ParseOption(options.arguments, "--game");
#ifdef TOY_DISTRIBUTION
    if (!requested) return nullptr;
    mode = LaunchMode::RunOnce;
    const auto* selected = requested->empty() && games.size() == 1
        ? &games.front() : FindGame(games, *requested);
    if (!selected || selected->isTool) return nullptr;
    return CreateGameApplication(*selected);
#else
    const auto project = ParseOption(options.arguments, "--project");
    const auto asset = ParseOption(options.arguments, "--asset");
    if (!requested || !project || !asset)
    {
        return nullptr;
    }
    // 名前が見つからないときは、起動画面から選べるようにする
    if (!requested->empty())
    {
        if (const GameRegistration* game = FindGame(games, *requested))
        {
            mode = LaunchMode::RunOnce;
            const auto path = [](std::string_view value) {
                return std::filesystem::path(std::u8string(value.begin(), value.end()));
            };
            return CreateGameApplication(*game, RenderBackendType::Unknown, path(*project), path(*asset));
        }
    }

    static std::string lastGame;
    bool cancelled = false;
    launcher::LaunchRequest request;
    const GameRegistration* choice = SelectGame(games, lastGame, cancelled, title, request);
    if (request.preview)
    {
        mode = LaunchMode::ReturnToLauncher;
        RenderBackendState::Get().Set(ReadPreferredBackend());
        return toylua::makePreview(std::move(*request.preview));
    }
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
        lastGame = choice->id;
    }
    mode = LaunchMode::ReturnToLauncher;
    return CreateGameApplication(*choice, request.backend);
#endif
}

} // namespace toy
