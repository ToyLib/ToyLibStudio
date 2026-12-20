#include "../../doc/toylib/CatchBar/Entry.h"
#include "TestSupport.h"
#include "Render/RenderBackendState.h"

int main(int argc, char** argv)
{
    using namespace game_entry::CatchBar;
    Round round;
    round.Press();
    CHECK(round.hits == 0);
    for (int i = 0; i < 3; ++i)
    {
        round.seconds = i + .5f;
        round.Press();
        if (i < 2)
        {
            round.Press();
        }
        CHECK(round.hits == i + 1);
    }
    CHECK(round.Won());
    round.Press();
    CHECK(!round.Finished() && round.hits == 0);
    round.seconds = 10;
    CHECK(round.Finished() && !round.Won());
    if (argc == 1)
    {
        return 0;
    }
    toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    Application app;
    if (!app.Initialize())
    {
        return 1;
    }
    auto timer = SDL_AddTimer(1000, [](void*, SDL_TimerID, Uint32) -> Uint32 {
        SDL_Event event{};
        event.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&event);
        return 0;
    }, nullptr);
    if (timer)
    {
        app.RunLoop();
    }
    app.Shutdown();
    return timer ? 0 : 1;
}
