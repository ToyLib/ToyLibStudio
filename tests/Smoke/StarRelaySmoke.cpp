#include "Render/RenderBackendState.h"
#include "ToyLib.h"
#include "ToyKit.h"
#include "TestSupport.h"
#include "../../Game/StarRelay/Scenes/RunScene.h"
#include <iostream>
#include "RelayDelivery.h"

struct RelaySmoke final : toy::Application
{
    game_entry::StarRelay::RunScene scene;
    int frame = 0;
    RelaySmoke() { toy::kit::StudioPaths::MountProject(*GetAssetManager(), "Game/StarRelay"); }
    void InitGame() override
    {
        CheckRelayDelivery(*this);
        GetActorManager()->Finalize();
        scene.Init({this});
        CHECK(!scene.LayoutBlocked() && scene.NPCs().contains("Master"));
        CHECK(scene.CheckScene().empty());
    }
    void UpdateGame(float dt) override
    {
        scene.Tick(dt);
        if (++frame == 5)
        {
            SDL_Event event{};
            event.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&event));
        }
    }
    void ShutdownGame() override { scene.Unload(); }
};

int main(int argc, char** argv)
{
    if (argc > 1) toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    RelaySmoke app;
    if (!app.Initialize()) return 1;
    app.RunLoop();
    app.Shutdown();
    CHECK(app.frame >= 5);
    std::cout << "StarRelaySmoke passed\n";
}
