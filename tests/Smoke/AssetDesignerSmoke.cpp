#include "AssetDesigner/ToolApplication.h"
#include "AssetBrowser/Library.h"
#include "GearUI/ImGuiSystem.h"
#include "Launcher/AssetLaunch.h"
#include "Render/RenderBackendState.h"
#include "TestSupport.h"
#include <SDL3/SDL.h>
#include <array>
#include <chrono>

int main(int argc, char** argv)
{
    namespace fs = std::filesystem;
    if (argc > 1) toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    const auto game = fs::absolute("Game/OniTaiji");
    const fs::path shot = "KitGear/Projectiles/FireBall.json";
    const auto root = fs::temp_directory_path() / ("AssetDesigner-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(root));
    struct Cleanup { fs::path root; ~Cleanup() { std::error_code ec; fs::remove_all(root, ec); } } cleanup{root};
    const auto other = root / "Game/Other";
    fs::create_directories((other / shot).parent_path());
    fs::copy_file(game / shot, other / shot);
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
    const auto requestExit = [] {
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        CHECK(SDL_PushEvent(&quit));
    };
    int frame = 0;
    auto driver = gui.RegisterPanel([&] {
        CHECK(frame < 100);
        if (++frame % 4) return;
        int step = frame / 4 - 1;
        if (step == 1)
        {
            CHECK(app.ActiveFile() == files[1]);
            app.Open(game, "KitGear/Objects/MissingPreviewFixture.json");
            return;
        }
        if (step > 1) --step;
        if (step >= 8)
        {
            switch (step)
            {
            case 8:
                CHECK(app.ActiveFile() == files.front());
                app.Forward();
                break;
            case 9:
                CHECK(app.ActiveFile() == files[1]);
                CHECK(!app.HasUnsavedChanges());
                app.NewAsset("Particles");
                break;
            case 10:
                CHECK(app.ActiveFile().empty() && app.HasUnsavedChanges());
                CHECK(!app.CloseActive() && !app.ReloadActive());
                app.Open(game, shot);
                break;
            case 11:
                CHECK(app.ActiveGame() == game && app.ActiveFile() == shot && app.HasUnsavedChanges());
                app.Open(other, shot);
                break;
            case 12:
                CHECK(app.ActiveGame() == other && app.ActiveFile() == shot);
                fs::rename(other / shot, other / "temporarily-hidden");
                CHECK(app.ReloadActive());
                break;
            case 13:
                CHECK(app.ActiveFile() == shot && app.ActiveGame() == other);
                fs::rename(other / "temporarily-hidden", other / shot);
                app.Back();
                break;
            case 14:
                CHECK(app.ActiveGame() == game && app.ActiveFile() == shot);
                app.Back();
                break;
            case 15:
                // The first exit request must leave the unsaved document alive.
                requestExit();
                break;
            case 16:
                CHECK(app.ActiveFile().empty() && !app.CloseActive());
                CHECK(app.HasUnsavedChanges());
                CHECK(app.CloseActive(studio::assets::AssetDesigner::Changes::Discard));
                break;
            case 17:
                CHECK(!app.HasUnsavedChanges());
                requestExit();
                break;
            }
            return;
        }
        int index = step < 5 ? step : 8 - step;
        CHECK(app.ActiveFile() == files.at(index));
        if (step < 4) app.Open(game, files.at(index+1));
        else app.Back();
    });
    app.RunLoop();
    driver.reset();
    app.Shutdown();
    CHECK(frame >= 76);
}
