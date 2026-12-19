#include "Engine/Core/ApplicationEntry.h"
#include "Engine/Core/Application.h"
#include "Engine/Runtime/SingleInstance.h"

#include <iostream>
#include <string_view>

#ifdef _WIN32
#include <Windows.h>
#include <iostream>

// ドライバ内クラッシュ等、cerr を吐く間もなく落ちるケースを
// ログに残すための最終防衛ライン（例外コード/アドレスのみ記録）
static LONG WINAPI ToyLibUnhandledExceptionFilter(EXCEPTION_POINTERS* info)
{
    std::cerr << "[FATAL] Unhandled exception. Code=0x" << std::hex
              << info->ExceptionRecord->ExceptionCode
              << " Address=" << info->ExceptionRecord->ExceptionAddress
              << std::dec << std::endl;
    std::cerr.flush();
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

// 起動するゲームは --game 名前 または --game=名前 で指定する。
// IDE などが追加したほかの引数は読み飛ばす。
static void ReadLaunchOptions(int argc, char** argv)
{
    constexpr std::string_view option = "--game";
    for (int i = 1; i < argc; ++i)
    {
        const std::string_view argument = argv[i];
        std::string_view value;
        if (argument == option)
        {
            if (i + 1 < argc)
            {
                value = argv[++i];
            }
        }
        else if (argument.starts_with("--game="))
        {
            value = argument.substr(option.size() + 1);
        }
        else
        {
            continue;
        }

        if (value.empty())
        {
            std::cerr << "[Launch] --game requires a name\n";
        }
        toy::GetLaunchOptions().game = value;
    }
}

int main(int argc, char** argv)
{
#ifdef _WIN32
    SetUnhandledExceptionFilter(ToyLibUnhandledExceptionFilter);
#endif

    //---------------------------------------------------------
    // シングルインスタンスチェック
    // ・アプリの多重起動を防ぐ
    // ・すでに起動中なら IsLocked() が false になる
    //---------------------------------------------------------
    toy::SingleInstance instance;
    if (!instance.IsLocked())
    {
        return 1;
    }

    ReadLaunchOptions(argc, argv);

    while (true)
    {
        auto mode = toy::LaunchMode::RunOnce;
        auto app = CreateUserApplication(mode);
        if (mode == toy::LaunchMode::Cancelled)
        {
            return 0;
        }
        if (!app || !app->Initialize())
        {
            return 2;
        }

        app->RunLoop();
        app->Shutdown();
        if (mode != toy::LaunchMode::ReturnToLauncher && toy::GetLaunchOptions().nextGame.empty())
        {
            return 0;
        }
    }
}
