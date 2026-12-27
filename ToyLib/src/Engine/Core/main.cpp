#include "Engine/Core/ApplicationEntry.h"
#include "Engine/Core/Application.h"
#include "Engine/Runtime/SingleInstance.h"
#include "Utils/Log.h"

#include <SDL3/SDL_messagebox.h>

#include <iostream>

#ifdef _WIN32
#include <Windows.h>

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

    if (argc > 1)
    {
        toy::GetLaunchOptions().arguments = {argv + 1, static_cast<size_t>(argc - 1)};
    }

    while (true)
    {
        auto mode = toy::LaunchMode::RunOnce;
        std::unique_ptr<toy::Application> app;
        try
        {
            app = CreateUserApplication(mode);
        }
        catch (const std::exception& e)
        {
            // Initialize より前（生成とマウント）の失敗もここで表示する。
            toy::LogError("Application startup failed: %s", e.what());
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Application startup failed", e.what(), nullptr);
            return 2;
        }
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
