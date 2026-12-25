#include "Launcher/SessionFiles.h"
#include "GearUI/Text.h"
#include "Launcher/Launcher.h"
#include "GearDebug/DebugMonitor.h"
#include "Utils/Log.h"
#include "KitStudio/GearPaths.h"
#include "LauncherWindow.h"
#include "../ToyLua/ToyPreview.h"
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
        if (!result.empty() || value.empty() || value.starts_with("--"))
        {
            std::cerr << "[Launch] " << key << " requires one value\n";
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

std::unique_ptr<ProcessLock> toolLock;

std::unique_ptr<Application> CreateGameApplication(
    const GameRegistration& game, RenderBackendType backend = RenderBackendType::Unknown,
    launcher::AssetLaunch asset = {})
{

    if (game.isTool)
    {
        toolLock = std::make_unique<ProcessLock>(launcher::ToolLockPath(game.id));
        if (!toolLock->Locked())
        {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "ToyKit Gear",
                kit::gear::Tr("Tool already running"), nullptr);
            return nullptr;
        }
    }
    // 前のゲームで決まった値が残るので、起動のたびに設定ファイルから読み直す
    RenderBackendState::Get().Set(game.ResolveBackend(ReadPreferredBackend(), backend));
    // Designer は生成時から選択されたアセットを参照できる。
    if (game.isTool)
    {
        launcher::AssetLaunch::Current() = std::move(asset);
    }
    auto app = game.create();
    if (!app)
    {
        launcher::AssetLaunch::Current() = {};
        return nullptr;
    }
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
        if (UsesStudio(game) && game.setup && !asset.game.empty() &&
            std::filesystem::equivalent(asset.game, directory, ec))
        {
            const auto id = asset.logical.parent_path().filename().string();
            if (kit::GearPaths::ValidId(id) && asset.logical == kit::GearPaths::Scene(id) / "Layout.json")
            {
                stage = id;
            }
        }
    }

    kit::gear::DebugMonitor::Attach(*app);
    if (game.setup)
    {
        game.setup(*app, std::move(stage));
    }
    return app;
}

} // namespace

std::unique_ptr<Application> CreateLauncherApplication(
    std::span<const GameRegistration> games, LaunchMode& mode, const char* title)
{
    auto& options = GetLaunchOptions();
    if (options.toolProcess)
    {
        const auto root = ParseOption(options.arguments, "--tool-root");
        if (!root) return nullptr;
        if (!root->empty())
        {
            namespace fs = std::filesystem;
            const fs::path path(std::u8string(root->begin(), root->end()));
            std::error_code ec;
            if (!path.is_absolute() || !fs::is_directory(path / "Game", ec) ||
                !fs::is_directory(path / "ToyLib/Settings", ec)) return nullptr;
            fs::current_path(path, ec);
            if (ec) return nullptr;
        }
    }
    toolLock.reset();
    if (options.toolProcess)
    {
        const auto dir = launcher::RunningBinary().parent_path();
        if (launcher::GenerationName(launcher::PathArgument(dir.filename())))
        {
            auto lease = dir;
            lease += ".lock";
            static ProcessLock session(lease, true);
            if (!session.Locked() || !std::filesystem::is_regular_file(dir / ".ready")) return nullptr;
        }
    }
    else if (std::any_of(games.begin(), games.end(), [](const auto& game) { return game.isTool; }))
    {
        launcher::CollectSessions(launcher::RunningBinary());
    }
    const auto nextGame = std::exchange(options.nextGame, {});
    auto asset = std::exchange(launcher::AssetLaunch::Current(), {});
    if (games.empty())
    {
        toy::LogError("[Launch] No games are registered");
        return nullptr;
    }

    const auto requested = ParseOption(options.arguments, "--game");
    const auto tool = ParseOption(options.arguments, "--tool");
    if (!requested || !tool) return nullptr;
    if (!tool->empty())
    {
        const auto* entry = FindGame(games, *tool);
        const auto backend = ParseOption(options.arguments, "--tool-backend");
        const auto project = ParseOption(options.arguments, "--project");
        const auto logical = ParseOption(options.arguments, "--asset");
        if (!entry || !entry->isTool || !requested->empty() || !nextGame.empty() ||
            !backend || (!backend->empty() && *backend != "GL" && *backend != "VK") ||
            !project || !logical || project->empty() != logical->empty())
        {
            LogError("[Launch] Invalid --tool request");
            return nullptr;
        }
        if (!project->empty())
        {
            namespace fs = std::filesystem;
            const auto path = [](std::string_view v) { return fs::path(std::u8string(v.begin(), v.end())); };
            asset = {path(*project), path(*logical)};
            std::error_code ec;
            const auto dir = fs::canonical(asset.game, ec);
            if (ec || (dir.parent_path() != fs::current_path() / "Game" &&
                       dir.parent_path() != fs::current_path() / "Sandbox") ||
                asset.logical.has_root_path() || *asset.logical.begin() != "KitGear" ||
                asset.logical.lexically_normal() != asset.logical) return nullptr;
            const auto file = kit::GearPaths(dir).Resolve(asset.logical);
            const auto rel = fs::relative(file, dir, ec);
            if (ec || rel.empty() || *rel.begin() == ".." || !fs::is_regular_file(file, ec)) return nullptr;
        }
        mode = LaunchMode::RunOnce;
        return CreateGameApplication(*entry, ParseRenderBackend(*backend), std::move(asset));
    }
    if (options.toolProcess) return nullptr;
    if (!nextGame.empty())
    {
        if (auto* next = FindGame(games, nextGame))
        {
            mode = requested->empty() ? LaunchMode::ReturnToLauncher : LaunchMode::RunOnce;
            auto app = CreateGameApplication(*next, RenderBackendType::Unknown, std::move(asset));
            if (!app && next->isTool && requested->empty()) mode = LaunchMode::RetryLauncher;
            return app;
        }
    }

    // 名前が見つからないときは、起動画面から選べるようにする
    if (!requested->empty())
    {
        if (const GameRegistration* game = FindGame(games, *requested))
        {
            mode = LaunchMode::RunOnce;
            return CreateGameApplication(*game);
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
    auto app = CreateGameApplication(*choice, request.backend);
    if (!app && choice->isTool) mode = LaunchMode::RetryLauncher;
    return app;
}

} // namespace toy
