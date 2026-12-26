#include "../../Game/CoolClock/Entry.h"
#include "ToyLib.h"
#include "Render/RenderBackendState.h"
#include "TestSupport.h"

int main()
{
    toy::RenderBackendState::Get().Set(toy::ParseRenderBackend("VK"));
    game_entry::CoolClock::Application app;
    auto* assets = app.GetAssetManager();
    assets->Mount(toy::Mount::Assets, "Game/CoolClock/Assets");
    CHECK(app.Initialize());
    CHECK(!app.GetApplicationUI());
    CHECK(assets->SplitPath(toy::Mount::Definitions).first != toy::Mount::Definitions);
    for (const auto* file : {"dial.glb", "hour.glb", "min.glb", "sec.glb", "cat.glb", "wolf.glb"})
    {
        CHECK(assets->GetMesh(toy::Mount::Assets, file));
    }
    const auto& env = app.GetEnvironmentSystem()->Settings();
    CHECK(env.sky == toy::SkyMode::None && env.lighting.mode == toy::LightingMode::Manual);
    CHECK(env.fog.base.MinDist == 1200 && env.fog.base.MaxDist == 1800);
    CHECK(SDL_AddTimer(1500, [](void*, SDL_TimerID, Uint32) -> Uint32 {
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quit);
        return 0;
    }, nullptr));
    app.RunLoop();
    app.Shutdown();
}
