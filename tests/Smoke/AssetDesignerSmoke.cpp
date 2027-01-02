#include "../../Game/ProjectData.h"
#include "AssetDesigner/Entry.h"
#include "AssetDesigner/DocumentActions.h"
#include <stdexcept>
#include "AssetBrowser/Library.h"
#include "GearUI/ImGuiSystem.h"
#include "Launcher/AssetLaunch.h"
#include "Render/RenderBackendState.h"
#include "TestSupport.h"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <cmath>
#include <array>
#include <chrono>

int main(int argc, char** argv)
{
    namespace fs = std::filesystem;
    {
        int changes{};
        studio::assets::DocumentActions actions;
        actions.Change(false, [&] { ++changes; });
        CHECK(changes == 1);
        actions.Try([]
        {
            throw std::runtime_error("save failed");
        });
        CHECK(actions.Failed() && actions.Status() == "save failed");
        actions.Message();
        CHECK(!actions.Failed() && actions.Status().empty());
        actions.Change(true, [&] { ++changes; });
        CHECK(changes == 1);
    }
    if (argc > 1) toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    const auto game = fs::absolute("Game/OniTaiji");
    const fs::path shot = "Definitions/Projectiles/FireBall.json";
    const auto root = fs::temp_directory_path() / ("AssetDesigner-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(root));
    struct Cleanup { fs::path root; ~Cleanup() { std::error_code ec; fs::remove_all(root, ec); } } cleanup{root};
    const auto other = root / "Game/Other";
    fs::create_directories((game_entry::ProjectData(other).Resolve(shot)).parent_path());
    fs::copy_file(game_entry::ProjectData(game).Resolve(shot), game_entry::ProjectData(other).Resolve(shot));
    studio::assets::Library library(studio::Project{game});
    const std::array<fs::path, 6> files{
        "Definitions/Objects/Campfire.json", "Definitions/Particles/Fire.json",
        "Definitions/Projectiles/OrbitVolley.json", "Definitions/Characters/Cactoro.json",
        "Definitions/Terrain/Field.terrain.json", "Definitions/Items/Peach.json"
    };
    for (auto& file : files)
    {
        CHECK(fs::is_regular_file(game_entry::ProjectData(game).Resolve(file)));
        CHECK(library.Designer(game_entry::ProjectData(game).Resolve(file)) == "AssetDesigner");
    }
    toy::launcher::AssetLaunch::Current() = {game, files.front()};
    studio::assets::AssetDesigner app;
    app.GetAssetManager()->Mount(toy::Mount::ToyKit, toy::kit::ProjectPaths::StandardRoot({}));
    app.SetDesktopWindowSize(1440, 900);
    auto& gui = toy::kit::gear::ImGuiSystem::Attach(app);
    CHECK(app.Initialize());
    auto* window = app.GetSDLWindow();
    CHECK(!app.IsFullScreen() && (SDL_GetWindowFlags(window) & SDL_WINDOW_HIGH_PIXEL_DENSITY));
    const auto display = SDL_GetDisplayForWindow(window);
    const float scale = SDL_GetDisplayContentScale(display);
    SDL_Rect usable{};
    CHECK(scale > 0 && SDL_GetDisplayUsableBounds(display, &usable));
    int initialW, initialH;
    CHECK(SDL_GetWindowSize(window, &initialW, &initialH));
    CHECK(initialW == std::min(int(1440 * scale), usable.w * 9 / 10));
    CHECK(initialH == std::min(int(900 * scale), usable.h * 9 / 10));
    const auto requestExit = [] {
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        CHECK(SDL_PushEvent(&quit));
    };
    int frame = 0;
    bool resized = false;
    auto driver = gui.RegisterPanel([&] {
        CHECK(frame < 100);
        int w, h, pixelsW, pixelsH;
        CHECK(SDL_GetWindowSize(window, &w, &h));
        CHECK(SDL_GetWindowSizeInPixels(window, &pixelsW, &pixelsH));
        const auto& io = ImGui::GetIO();
        CHECK(std::abs(io.DisplaySize.x * scale - w) < 1.f);
        CHECK(std::abs(io.DisplaySize.y * scale - h) < 1.f);
        CHECK(std::abs(io.DisplaySize.x * io.DisplayFramebufferScale.x - pixelsW) < 1.f);
        CHECK(std::abs(io.DisplaySize.y * io.DisplayFramebufferScale.y - pixelsH) < 1.f);
        if (frame == 1) CHECK(SDL_SetWindowSize(window, initialW - 80, initialH));
        if (frame >= 10 && w == initialW - 80 && h == initialH) resized = true;
        if (++frame % 4) return;
        int step = frame / 4 - 1;
        if (step == 1)
        {
            CHECK(app.ActiveFile() == files[1]);
            app.Open(game, "Definitions/Objects/MissingPreviewFixture.json");
            return;
        }
        if (step > 1) --step;
        if (step >= 10)
        {
            switch (step - 2)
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
                fs::rename(game_entry::ProjectData(other).Resolve(shot), other / "temporarily-hidden");
                CHECK(app.ReloadActive());
                break;
            case 13:
                CHECK(app.ActiveFile() == shot && app.ActiveGame() == other);
                fs::rename(other / "temporarily-hidden", game_entry::ProjectData(other).Resolve(shot));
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
        int index = step < 6 ? step : 10 - step;
        CHECK(app.ActiveFile() == files.at(index));
        if (step < 5) app.Open(game, files.at(index+1));
        else app.Back();
    });
    app.RunLoop();
    driver.reset();
    app.Shutdown();
    CHECK(frame >= 76 && resized);
}
