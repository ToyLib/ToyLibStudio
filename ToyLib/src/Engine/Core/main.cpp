#include "Engine/Core/ApplicationEntry.h"
#include "Engine/Core/Application.h"
#include "Engine/Runtime/SingleInstance.h"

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
    auto& options = toy::GetLaunchOptions();
    if (argc > 0) options.executable = argv[0];
    if (argc > 1) options.arguments = {argv + 1, static_cast<size_t>(argc - 1)};
    for (std::string_view arg : options.arguments)
        options.toolProcess |= arg == "--tool" || arg.starts_with("--tool=");
    // A --tool request must pass registration validation and acquire its own tool lock.
    std::unique_ptr<toy::SingleInstance> instance;
    if (!options.toolProcess)
    {
        instance = std::make_unique<toy::SingleInstance>();
        if (!instance->IsLocked()) return 1;
    }

    while (true)
    {
        auto mode = toy::LaunchMode::RunOnce;
        auto app = CreateUserApplication(mode);
        if (options.toolProcess && mode != toy::LaunchMode::RunTool) return 2;
        if (mode == toy::LaunchMode::RetryLauncher) continue;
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
        if (mode == toy::LaunchMode::RunTool ||
            (mode != toy::LaunchMode::ReturnToLauncher && options.nextGame.empty()))
        {
            return 0;
        }
    }
}
