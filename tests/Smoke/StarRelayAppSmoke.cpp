// 本編の Application をそのまま起動し、Kit 単体でシーンを確認する。
#include "../../Game/StarRelay/Entry.h"
#include "../../Game/StarRelay/Scenes/RunScene.h"
#include "Render/RenderBackendState.h"
#include "TestSupport.h"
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
    CHECK(app.GetAssetManager()->SplitPath(toy::Mount::Definitions).first != toy::Mount::Definitions);
    app.SetInitialVirtualResolution(VirtualWidth, VirtualHeight);
    CHECK(!app.GetApplicationUI());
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
        CHECK(!app.GetApplicationUI());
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
    CHECK(!std::filesystem::exists("Game/StarRelay/KitGear"));
    std::cout << "StarRelay application passed\n";
}
