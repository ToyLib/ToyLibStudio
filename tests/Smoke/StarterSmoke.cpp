#include "CharacterRendering.h"
#include "../../Game/ProjectData.h"
#include "Render/RenderBackendState.h"
#include "Entry.h"
#include "Scenes/RunScene.h"
#include "TestSupport.h"
#include <iostream>

struct StarterSmoke final : toy::Application
{
    using RunScene = game_entry::StarterFixture::RunScene;
    toy::kit::GameFlow flow{this};
    RunScene* scene = nullptr;
    int frame = 0;
    StarterSmoke()
    {
        game_entry::ProjectData::Mount(*GetAssetManager(), "Fixtures/StarterFixture");
    }
    void InitGame() override
    {
        CHECK(flow.RegisterScene(RunScene::SceneID, [this] {
            auto run = std::make_unique<RunScene>();
            scene = run.get();
            return run;
        }));
        CHECK(flow.SetInitialScene(RunScene::SceneID));
        flow.Update(2.f);
        const auto issues = scene->CheckScene();
        for (const auto& issue : issues)
        {
            std::cerr << issue << '\n';
        }
        CHECK(scene->GetEnvironment() && issues.empty() && scene->player && scene->Hud().Text("Goal"));
        tests::CheckCharacterRendering(*scene->player, true, 1.01f);
        CHECK(scene->GetAudio().Settings().mode == toy::kit::BGMMode::Stop);
        CHECK(!scene->LayoutBlocked() && scene->round.Remaining() == 15);
    }
    void ProcessInput(const toy::InputState& input) override { flow.ProcessInput(input); }
    void UpdateGame(float dt) override
    {
        if (frame++ == 0)
        {
            flow.Update(dt);
            CHECK(scene->round.Remaining() == 15);
            scene->round.Start();
            scene->round.Penalize(14.99f);
            return;
        }
        flow.Update(.02f);
        CHECK(scene->round.Status() == toy::kit::TimedRound::State::TimedOut);
        CHECK(GetUIStack()->IsGamePaused());
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        CHECK(SDL_PushEvent(&quit));
    }
    void ShutdownGame() override { flow.Shutdown(); }
};

int main(int argc, char** argv)
{
    if (argc > 1)
    {
        toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    }
    {
        game_entry::StarterFixture::Application project;
        CHECK(project.GetAssetManager()->ResolvePath(toy::Mount::Definitions, {}) == "Game/StarterFixture/KitGear");
    }
    StarterSmoke app;
    if (!app.Initialize())
    {
        return 1;
    }
    app.RunLoop();
    app.Shutdown();
    CHECK(app.frame >= 2);
    std::cout << "StarterSmoke passed\n";
}
