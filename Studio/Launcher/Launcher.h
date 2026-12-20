#pragma once

#include "Engine/Core/ApplicationEntry.h"
#include "KitCore/ProjectPaths.h"
#include "Render/RenderBackendState.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace toy
{

// 起動画面の登録項目。isTool で表示先を選び、選択された項目の create でアプリを生成する。
struct GameRegistration
{
    std::string_view id;    // --game で指定する名前
    std::string_view label; // 一覧の表示名 (終端のある文字列を指すこと)
    std::unique_ptr<Application> (*create)();
    std::optional<int> priority; // 並び順 (一覧を作る側で並べ替える)
    bool isTool { false };         // ゲーム一覧ではなく、メニューの「ToyLib Studio」に出す
    bool separatorBefore { false }; // ツール項目の前に区切り線を表示する
    const char* frameworkBadge { nullptr }; // 制作に使用したライブラリの表示名
    bool sandbox { false };
    bool vulkanOnly { false };
    // ビルド時に作品ごとに固定する。第2引数はツールから指定された編集対象のシーン ID。
    void (*setup)(Application&, std::string) { nullptr };
    // Entry.h の ProjectMount を再マウントと Studio 表示に共有する。
    decltype(&kit::ProjectPaths::Mount) mount { kit::ProjectPaths::Mount };

    // GL を組み込んでいない場合と Vulkan 専用作品では Vulkan を使う。
    // 両対応の作品は起動ボタンの選択を優先し、指定のない直接起動には設定値を使う。
    constexpr RenderBackendType ResolveBackend(RenderBackendType preferred,
                                               RenderBackendType requested = RenderBackendType::Unknown) const
    {
        if (!OpenGLEnabled || vulkanOnly)
        {
            return RenderBackendType::Vulkan;
        }
        return requested == RenderBackendType::Unknown ? preferred : requested;
    }

    std::filesystem::path ProjectDirectory() const
    {
        return std::filesystem::path(sandbox ? "Sandbox" : "Game") / id;
    }
};

// 起動画面でゲームを選んで生成する。ゲームの終了後は起動画面に戻る
// --game <id> が指定されていれば、起動画面を出さずに生成し、終了したらアプリも終わる
std::unique_ptr<Application> CreateLauncherApplication(
    std::span<const GameRegistration> games, LaunchMode& mode,
    const char* title = "ToyLib Game Launcher");

} // namespace toy

//-------------------------------------------------------------
// TOYLIB_REGISTER_LAUNCHER(games [, title])
// ・起動時に CreateLauncherApplication へ渡す作品一覧とタイトルを登録する。
// ・games は toy::GameRegistration の配列
//-------------------------------------------------------------
#define TOYLIB_REGISTER_LAUNCHER(games, ...) \
    std::unique_ptr<toy::Application> CreateUserApplication(toy::LaunchMode& mode) \
    { \
        return toy::CreateLauncherApplication(games, mode __VA_OPT__(,) __VA_ARGS__); \
    }
