#include "../../Game/ProjectData.h"
#include "KitCore/Project/ProjectPaths.h"
#include "KitCharacter/Definition/CharacterCatalog.h"
#include "Render/RenderBackendState.h"
#include "ToyLib.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "ToyKit.h"
#include "TestSupport.h"
#include "../../Game/StarRelay/Scenes/RunScene.h"
#include <iostream>
#include <cstdio>
#include <fstream>
#include <chrono>
#include "RelayDelivery.h"

#include "RelayProbe.h"

struct RelaySmoke final : toy::Application
{
    toy::kit::GameFlow flow{this};
    game_entry::StarRelay::RunScene* scene = nullptr;
    int created = 0;
    int frame = 0;
    bool timeout = false;
    std::filesystem::path alternate;
    ~RelaySmoke() override
    {
        if (!alternate.empty())
        {
            std::error_code ec;
            std::filesystem::remove_all(alternate, ec);
        }
    }
    void Mount()
    {
        namespace fs = std::filesystem;
        fs::path game = "Game/StarRelay";
        CHECK(!fs::exists(game / "KitGear"));
        if (timeout)
        {
            // 古いビルドの Studio を一時コピーで再現する。再開後も作品の定義だけを使う。
            auto dir = fs::current_path() / ("RelayStale-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
            CHECK(fs::create_directory(dir));
            alternate = dir;
            game = dir / "StarRelay";
            const auto studio = game / "KitGear";
            for (const auto& root : {studio, game / "Assets"})
            {
                const auto dir = root / "Scenes/Run/Environments";
                fs::create_directories(dir);
                std::ofstream(dir / (root == studio ? "Old.json" : "Local.json")) << "{}";
            }
            auto extra = game_entry::StarRelay::MakeMaster({});
            extra.id = "OldGuide";
            extra.stateGraph = "OldGuide";
            toy::kit::character::SaveCharacter(game_entry::ProjectData(game), studio / "Characters", extra);
            CHECK(toy::kit::character::ScanCharacters(game_entry::ProjectData(game)).contains(extra.id));
            fs::create_directories(studio / "Scripts/Behaviors");
            std::ofstream(studio / "Scripts/Behaviors/Welcome.json") << "broken";
            fs::create_directories(studio / "BehaviorOverrides");
            std::ofstream(studio / "BehaviorOverrides/Toby.json") << "broken";
            std::ofstream(studio / "BehaviorOverrides/Master.json") << "broken";
        }
        toy::kit::ProjectPaths::Mount(*GetAssetManager(), game);
    }
    void InitGame() override
    {
#if TOY_ENABLE_OPENGL
        // Automated smoke runs do not need a display refresh to advance.
        if (SDL_GL_GetCurrentContext())
        {
            GetRenderer()->SetVSync(false);
        }
#endif
        if (timeout)
        {
            toy::kit::SceneEnvironment runtime(*this, nullptr, std::make_shared<toy::kit::ParticleCatalog>());
            // StarRelay は定義をマウントしない。KitGear と Assets のどちらもプリセットの探索対象外。
            const toy::kit::DefinitionPaths paths(*GetAssetManager());
            CHECK(paths.DataRoot().empty());
            toy::kit::EnvironmentEditing probe(runtime, toy::kit::EnvironmentDocument(paths, "Run", runtime.Runtime().Settings()));
            CHECK(probe.Document().Presets().empty());
            CHECK(!runtime.SwitchPreset("Old"));
            CHECK(!probe.SaveAs("Definitions/Scenes/Run/Environments/Unexpected.json", false));
        }
        CheckRelayDelivery(*this);
        GetActorManager()->Finalize();
        CHECK(flow.RegisterScene("Run", [this] {
            auto run = std::make_unique<game_entry::StarRelay::RunScene>();
            scene = run.get();
            ++created;
            return run;
        }));
        flow.EnablePauseMenu({.restart = true});
        CHECK(flow.SetInitialScene("Run"));
    }
    void UpdateGame(float) override
    {
        using game_entry::RelayProbe;
        flow.Update(.1f);
        if (++frame == 15)
        {
            RelayProbe::Ready(*scene);
            RelayProbe::Exercise(*scene, GetSDLWindow(), timeout);
        }
        if (frame == 17)
        {
            CHECK(flow.RequestRestart());
        }
        if (frame == 45)
        {
            CHECK(created == 2);
            RelayProbe::Ready(*scene);
            SDL_Event event{};
            event.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&event));
        }
    }
    void ShutdownGame() override { flow.Shutdown(); }
};

int main(int argc, char** argv)
{
    if (argc > 1)
    {
        toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    }
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0xF00D/0xCAFE");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    RelaySmoke app;
    app.timeout = argc > 2 && std::string_view(argv[2]) == "--timeout";
    app.Mount();
    if (!app.Initialize())
    {
        return 1;
    }
    app.RunLoop();
    app.Shutdown();
    CHECK(app.frame >= 45);
    std::cout << "StarRelaySmoke passed\n";
}
