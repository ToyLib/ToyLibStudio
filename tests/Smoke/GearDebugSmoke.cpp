// GearDebug だけを登録したアプリで F3 と F4 の入力・描画・終了を確認する。
#include "TestSupport.h"
#include "../../ToyLib/src/Input/InputDevices.h"
#include "Engine/Core/Application.h"
#include "Asset/AssetManager.h"
#include "GearDebug/DebugMonitor.h"
#include "Render/RenderBackendState.h"
#include <iostream>

namespace gear = toy::kit::gear;

namespace {
struct DebugApp final : toy::Application
{
    int frame{};
    void Press(SDL_Scancode key)
    {
        toy::detail::InputDevices devices;
        toy::InputState input;
        bool down[SDL_SCANCODE_COUNT]{};
        down[key] = true;
        devices.SampleKeyboard(input, down, {});
        GetApplicationUI()->ProcessInput(input);
    }

    void InitGame() override
    {
        CHECK(!gear::DebugMonitor::Get(*this));
    }

    void UpdateGame(float) override
    {
        auto* gui = gear::ImGuiSystem::Get(*this);
        auto* monitor = gear::DebugMonitor::Get(*this);
        CHECK(gui && !gui->CanEditScenes() && !gui->HasEditorWindow());
        CHECK(bool(monitor) == IsDeveloperMode());
        switch (frame++)
        {
        case 0:
            Press(SDL_SCANCODE_F3);
            Press(SDL_SCANCODE_F4);
            CHECK(!monitor || (monitor->IsEnabled() && monitor->IsDetailsEnabled()));
            break;
        case 3:
            CHECK(gui->HasMonitorWindow() == (monitor && UsesEditorWindow()));
            Press(SDL_SCANCODE_F3);
            CHECK(!monitor || monitor->IsProfilerVisible());
            Press(SDL_SCANCODE_F3);
            CHECK(!monitor || (!monitor->IsEnabled() && monitor->IsDetailsEnabled()));
            break;
        case 5:
            Press(SDL_SCANCODE_F4);
            Press(SDL_SCANCODE_F3);
            CHECK(!monitor || (!monitor->IsDetailsEnabled() && monitor->IsEnabled()));
            break;
        case 7:
            CHECK(!gui->HasMonitorWindow());
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&quit));
            break;
        }
    }
};
}

int main(int argc, char** argv)
{
    if (argc > 1)
    {
        toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    }
    DebugApp app;
    gear::DebugMonitor::Attach(app);
    auto* ui = app.GetApplicationUI();
    gear::DebugMonitor::Attach(app);
    CHECK(ui && app.GetApplicationUI() == ui);
    CHECK(app.Initialize());
    CHECK(!app.GetAssetManager()->FindMount(toy::Mount::ToyKit));
    app.RunLoop();
    app.Shutdown();
    CHECK(app.frame >= 8 && !gear::DebugMonitor::Get(app));
    std::cout << "GearDebugSmoke passed (developer=" << app.IsDeveloperMode() << ")\n";
}
