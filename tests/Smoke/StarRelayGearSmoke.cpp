#include "../../Game/StarRelayGear/Entry.h"
#include "../../Game/StarRelayGear/Scenes/RunScene.h"
#include "RelayProbe.h"
#include "Physics/PhysWorld.h"
#include "Render/RenderBackendState.h"
#include <iostream>

int main(int argc, char** argv)
{
    using game_entry::RelayProbe;
    using game_entry::StarRelayGear::RunScene;
    toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argc > 1 ? argv[1] : "VK"));
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0xF00D/0xCAFE");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    game_entry::StarRelayGear::Application app;
    CHECK(app.Initialize());
    auto& flow = app.GetGameFlow();
    for (bool timeout : {false, true})
    {
        if (timeout) CHECK(flow.RequestRestart());
        for (int i = 0; i < 30; ++i)
        {
            flow.Update(.05f);
            app.GetPhysWorld()->Step();
            app.GetActorManager()->Update(.05f, false);
            app.GetActorManager()->Finalize();
        }
        auto* scene = dynamic_cast<RunScene*>(flow.CurrentScene());
        CHECK(scene && flow.CurrentRegisteredID() == "Run");
        RelayProbe::Ready(*scene, true);
        RelayProbe::Exercise(*scene, app.GetSDLWindow(), timeout);
    }
    app.Shutdown();
    std::cout << "StarRelayGearSmoke passed\n";
}
