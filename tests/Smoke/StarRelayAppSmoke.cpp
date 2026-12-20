// 本編の Application をそのまま起動し、GearDebug の有無で同じシーンを確認する。
#include "../../Game/StarRelay/Entry.h"
#include "../../Game/StarRelay/Scenes/RunScene.h"
#include "Render/RenderBackendState.h"
#include "TestSupport.h"
#if TOY_TEST_RELAY_DEBUG
#include "GearDebug/DebugMonitor.h"
#include "../../ToyLib/src/Input/InputDevices.h"
#endif
#include <iostream>

int main(int argc, char** argv)
{
    using namespace game_entry::StarRelay;
    using Event = toy::kit::GameFlow::SceneEvent;
    if (argc > 1)
    {
        toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    }
    Application app;
    app.SetInitialVirtualResolution(VirtualWidth, VirtualHeight);
    CHECK(!app.GetApplicationUI());
#if TOY_TEST_RELAY_DEBUG
    namespace gear = toy::kit::gear;
    gear::DebugMonitor::Attach(app);
    CHECK(app.GetApplicationUI());
#endif
    auto& flow = app.GetGameFlow();
    int ready = 0;
    auto subscription = flow.SubscribeSceneEvents([&](Event event) {
        if (event != Event::Ready)
        {
            return;
        }
        CHECK(flow.CurrentRegisteredID() == RunScene::SceneID);
        auto* scene = dynamic_cast<RunScene*>(flow.CurrentScene());
        CHECK(scene && !scene->LayoutBlocked() && scene->CheckScene().empty());
        CHECK(scene->Players().contains("Toby") && scene->NPCs().contains("Master"));
#if TOY_TEST_RELAY_DEBUG
        auto* ui = gear::ImGuiSystem::Get(app);
        CHECK(ui && !ui->CanEditScenes());
        auto* monitor = gear::DebugMonitor::Get(app);
        CHECK(bool(monitor) == app.IsDeveloperMode());
        if (monitor && ready == 0)
        {
            toy::detail::InputDevices devices;
            toy::InputState input;
            bool down[SDL_SCANCODE_COUNT]{};
            down[SDL_SCANCODE_F3] = true;
            devices.SampleKeyboard(input, down, {});
            app.GetApplicationUI()->ProcessInput(input);
            CHECK(monitor->IsEnabled());
        }
#else
        CHECK(!app.GetApplicationUI());
#endif
        if (++ready == 1)
        {
            CHECK(flow.RequestRestart());
            return;
        }
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        CHECK(SDL_PushEvent(&quit));
    });
    CHECK(app.Initialize());
    app.RunLoop();
    app.Shutdown();
    CHECK(ready == 2 && !flow.CurrentScene());
    CHECK(!std::filesystem::exists("Game/StarRelay/Studio"));
    std::cout << "StarRelay application passed\n";
}
