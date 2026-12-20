#include "Entry.h"
#include "Engine/Runtime/SingleInstance.h"
#include <SDL3/SDL.h>
#include <filesystem>
#include <iostream>
#include <string_view>

namespace game = game_entry::TOY_GAME_ID;

int main(int argc, char** argv)
{
    toy::SingleInstance instance;
    if (!instance.IsLocked())
    {
        return 1;
    }
    const char* base = SDL_GetBasePath();
    if (!base)
    {
        return 2;
    }
    std::filesystem::current_path(std::filesystem::path(reinterpret_cast<const char8_t*>(base)));
    game::Application app;
    app.SetInitialVirtualResolution(game::VirtualWidth, game::VirtualHeight);
    if (!app.Initialize())
    {
        return 2;
    }
    if (app.IsDeveloperMode())
    {
        std::cerr << "Standalone distribution requires developerMode.enabled=false\n";
        app.Shutdown();
        return 3;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--smoke")
    {
        SDL_AddTimer(2500, [](void*, SDL_TimerID, Uint32) -> Uint32 {
            SDL_Event event{};
            event.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&event);
            return 0;
        }, nullptr);
    }
    app.RunLoop();
    app.Shutdown();
    std::cout << "Standalone game stopped cleanly\n";
}
