#include "Engine/Core/ApplicationEntry.h"
#include "Engine/Core/Application.h"
#include "Engine/Runtime/SingleInstance.h"

#include <iostream>
#include "Engine/Runtime/ResourceRoot.h"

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
    // Resolve settings and project paths before constructing any application.
    try
    {
        const auto dir = toy::resources::ExecutableDirectory();
#ifdef TOY_DISTRIBUTION
        toy::resources::Enter(dir);
#else
        toy::resources::Enter(toy::resources::DevelopmentRoot(dir, {argv + 1, size_t(argc - 1)}, false));
#endif
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 2;
    }

    // シングルインスタンスチェック
    // ・アプリの多重起動を防ぐ
    // ・すでに起動中なら IsLocked() が false になる
    //---------------------------------------------------------
    // A browser can open the stage while the launcher is still running.
    bool separateEditor = false;
#ifdef TOY_STUDIO_LAUNCHER
    for (int i = 1; i < argc; ++i) separateEditor |= std::string_view(argv[i]) == "--asset";
#endif
    std::unique_ptr<toy::SingleInstance> instance;
    if (!separateEditor) instance = std::make_unique<toy::SingleInstance>();
    if (instance && !instance->IsLocked())
    {
        return 1;
    }

    if (argc > 0) toy::GetLaunchOptions().executable = argv[0];
    if (argc > 1)
    {
        toy::GetLaunchOptions().arguments = {argv + 1, static_cast<size_t>(argc - 1)};
    }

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
        if (mode != toy::LaunchMode::ReturnToLauncher)
        {
            return 0;
        }
    }
}
