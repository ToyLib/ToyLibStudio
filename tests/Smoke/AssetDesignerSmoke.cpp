#include "AssetDesigner/Entry.h"
#include "AssetBrowser/Library.h"
#include "GearUI/ImGuiSystem.h"
#include "Launcher/AssetLaunch.h"
#include "Render/RenderBackendState.h"
#include "TestSupport.h"
#include <SDL3/SDL.h>
#include <array>

int main(int argc, char** argv)
{
    namespace fs = std::filesystem;
    if (argc > 1) toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    const auto game = fs::absolute("Game/OniTaiji");
    studio::assets::Library library(game);
    const std::array<fs::path, 5> files{
        "KitGear/Objects/Campfire.json", "KitGear/Particles/Fire.json",
        "KitGear/Projectiles/OrbitVolley.json", "KitGear/Characters/Cactoro.json",
        "KitGear/Terrain/Field.terrain.json"
    };
    for (auto& file : files)
    {
        CHECK(fs::is_regular_file(game / file));
        CHECK(library.Designer(game / file) == "AssetDesigner");
    }
    toy::launcher::AssetLaunch::Current() = {game, files.front()};
    studio::assets::AssetDesigner app;
    auto& gui = toy::kit::gear::ImGuiSystem::Attach(app);
    CHECK(app.Initialize());
    int frame = 0;
    auto driver = gui.RegisterPanel([&] {
        if (++frame % 4) return;
        int step = frame / 4 - 1;
        if (step == 1)
        {
            CHECK(app.ActiveFile() == files[1]);
            app.Open(game, "KitGear/Objects/MissingPreviewFixture.json");
            return;
        }
        if (step > 1) --step;
        int index = step < 5 ? step : 8 - step;
        CHECK(app.ActiveFile() == files.at(index));
        if (step < 4) app.Open(game, files.at(index+1));
        else if (step < 8) app.Back();
        else
        {
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&quit));
        }
    });
    app.RunLoop();
    driver.reset();
    app.Shutdown();
    CHECK(frame >= 40);
}
