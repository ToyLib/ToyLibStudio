#pragma once

#include <memory>
#include <span>
#include <string>
#include "Engine/Core/Application.h"

namespace toy
{
enum class LaunchMode
{
    RunOnce,
    RunTool,
    ReturnToLauncher,
    RetryLauncher,
    Cancelled
};

// main の引数を起動側に渡す。作品や開発機能の選択は Studio が解釈する。
struct LaunchOptions
{
    std::span<const char* const> arguments; // 実行ファイル名を除く
    bool toolProcess = false;
    std::string executable;
    std::string nextGame; // アプリ終了後に直接開く登録 ID
};

inline LaunchOptions& GetLaunchOptions()
{
    static LaunchOptions options;
    return options;
}
}

//-------------------------------------------------------------
// CreateUserApplication(toy::LaunchMode& mode)
// ・ユーザー側（ゲーム側）が定義する Application 派生クラスを生成するための関数。
// ・起動を取り消した場合は mode に LaunchMode::Cancelled を設定し、nullptr を返す。
// ・終了後に再選択する場合は mode に LaunchMode::ReturnToLauncher を設定する。
// ・メイン関数（ToyLib 内部）がこの関数を呼び、ユーザーアプリを起動する。
// ・TOYLIB_REGISTER_APP マクロを使うことで自動的に実装される。
//-------------------------------------------------------------
std::unique_ptr<toy::Application> CreateUserApplication(toy::LaunchMode& mode);


//-------------------------------------------------------------
// TOYLIB_REGISTER_APP(AppType, ...)
// ・ユーザーアプリ（Application 派生クラス）を登録するマクロ。
// ・AppType のコンストラクタ引数をそのまま渡せる。
// ・実体となる CreateUserApplication(toy::LaunchMode& mode) を自動実装する。
//
// 【使用例】
//     TOYLIB_REGISTER_APP(MyGameApp, "My Title", 1280, 720)
//
// これにより、ToyLib 内の main() から MyGameApp が生成されて実行される。
//-------------------------------------------------------------
#define TOYLIB_REGISTER_APP(AppType, ...) \
    std::unique_ptr<toy::Application> CreateUserApplication(toy::LaunchMode&) \
    { \
        return std::make_unique<AppType>(__VA_ARGS__); \
    }
