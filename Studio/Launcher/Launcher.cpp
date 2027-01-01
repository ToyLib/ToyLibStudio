#include "Launcher/AssetLaunch.h"
#include "Launcher/Launcher.h"
#include "GearDebug/DebugMonitor.h"
#include "Utils/Log.h"
#include "../../Game/ProjectData.h"
#include "LauncherWindow.h"
#include "../ToyLua/ToyPreview.h"
#include "Render/RenderBackendState.h"
#include "Engine/Core/StartupSettings.h"
#include "KitCore/Project/ProjectDefinitionResolver.h"

#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include <utility>

namespace toy
{
namespace
{

// IDE が追加する引数は無視する。
std::optional<std::string_view> ParseGame(std::span<const char* const> args)
{
    std::string_view result;
    for (size_t i = 0; i < args.size(); ++i)
    {
        const std::string_view arg = args[i];
        const auto split = arg.find('=');
        const auto key = arg.substr(0, split);
        if (key != "--game")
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
    return ParseRenderBackend(ReadStartupSettings().backend);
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
    return !game.isTool && game.mount == game_entry::ProjectData::Mount;
}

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
            tools.push_back({game.id, game.label.data(), nullptr, game.separatorBefore});
        }
    }

    request = launcher::RunLauncherWindow(labels, tools, selected, cancelled, title);
    return request.row < 0 ? nullptr : rows[request.row];
}

std::unique_ptr<Application> CreateGameApplication(
    std::span<const GameRegistration> games, const GameRegistration& game,
    RenderBackendType backend = RenderBackendType::Unknown,
    launcher::AssetLaunch asset = {})
try
{
    // 前のゲームで決まった値が残るので、起動のたびに設定ファイルから読み直す
    RenderBackendState::Get().Set(game.ResolveBackend(ReadPreferredBackend(), backend));
    // Designer は生成時から選択されたアセットを参照できる。
    if (game.isTool)
    {
        if (game.id == "FlowDesigner")
        {
            asset.playableProjects.clear();
            for (const auto& candidate : games)
            {
                if (UsesStudio(candidate) && candidate.setup)
                {
                    asset.playableProjects.push_back(candidate.ProjectDirectory());
                }
            }
        }
        launcher::AssetLaunch::Current() = std::move(asset);
    }
    auto app = game.create();
    if (!app)
    {
        launcher::AssetLaunch::Current() = {};
        return nullptr;
    }
    std::string stage;
    std::string phase;
    if (game.isTool)
    {
        app->SetDesktopWindowSize(1440, 900);
    }
    else
    {
        auto& assets = *app->GetAssetManager();
        const auto directory = game.ProjectDirectory();
        // Game と Sandbox で基点が変わる場合も、作品の登録と同じマウントを使う。
        if (kit::ProjectPaths::Base(assets) != directory)
        {
            try { game.mount(assets, directory); }
            catch (const std::exception& e) { throw kit::StartupError("Mounts", e.what()); }
        }
        // macOS の /var と /private/var のように同じ作品を指す別表記も受け付ける。
        std::error_code ec;
        if (UsesStudio(game) && game.setup && !asset.game.empty() &&
            std::filesystem::equivalent(asset.game, directory, ec))
        {
            const auto id = asset.logical.parent_path().filename().string();
            using Paths = kit::DefinitionPaths;
            if (Paths::ValidId(id) && !asset.phase.empty() &&
                asset.logical == Paths::ScenePath(id, Paths::SceneFile::Phases))
            {
                stage = id;
                phase = asset.phase;
                // ゲーム終了時には同じ作品・フェーズの編集に戻る。
                GetLaunchOptions().nextGame = "FlowDesigner";
                launcher::AssetLaunch::Current() = std::move(asset);
            }
            else if (Paths::ValidId(id) && asset.logical == Paths::ScenePath(id, Paths::SceneFile::Layout))
            {
                stage = id;
            }
        }
    }

    // 作品未選択のツールでも共通フォントを使う。作品のマウントを優先する。
    auto& assets = *app->GetAssetManager();
    if (!assets.FindMount(Mount::ToyKit))
        assets.Mount(Mount::ToyKit, kit::ProjectPaths::StandardRoot({}));
    kit::gear::DebugMonitor::Attach(*app);
    if (game.setup)
    {
        game.setup(*app, std::move(stage), std::move(phase));
    }
    return app;
}
catch (const std::exception& e)
{
    launcher::AssetLaunch::Current() = {};
    // 表示と終了は起動境界の main に任せる。
    throw std::runtime_error(game.ProjectDirectory().generic_string() + ": " + e.what());
}

} // namespace

std::unique_ptr<Application> CreateLauncherApplication(
    std::span<const GameRegistration> games, LaunchMode& mode, const char* title)
{
    auto& options = GetLaunchOptions();
    const auto nextGame = std::exchange(options.nextGame, {});
    auto asset = std::exchange(launcher::AssetLaunch::Current(), {});
    if (games.empty())
    {
        toy::LogError("[Launch] No games are registered");
        return nullptr;
    }

    const auto requested = ParseGame(options.arguments);
    if (!requested)
    {
        return nullptr;
    }
    if (!nextGame.empty())
    {
        if (auto* next = FindGame(games, nextGame))
        {
            mode = requested->empty() ? LaunchMode::ReturnToLauncher : LaunchMode::RunOnce;
            return CreateGameApplication(games, *next, RenderBackendType::Unknown, std::move(asset));
        }
    }

    // 名前が見つからないときは、起動画面から選べるようにする
    if (!requested->empty())
    {
        if (const GameRegistration* game = FindGame(games, *requested))
        {
            mode = LaunchMode::RunOnce;
            return CreateGameApplication(games, *game);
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
    return CreateGameApplication(games, *choice, request.backend);
}

} // namespace toy
