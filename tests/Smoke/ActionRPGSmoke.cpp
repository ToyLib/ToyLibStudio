#include "CharacterRendering.h"
#include "../../Game/ProjectData.h"
#include "Render/RenderBackendState.h"
#include "Entry.h"
#include "Scenes/RunScene.h"
#include "TestSupport.h"
#include <iostream>

struct ActionRPGSmoke final : toy::Application
{
    using RunScene = game_entry::ActionRPGFixture::RunScene;
    toy::kit::GameFlow flow{this};
    RunScene* scene{};
    int frame{};
    ActionRPGSmoke()
    {
        game_entry::ProjectData::Mount(*GetAssetManager(), "Fixtures/ActionRPGFixture");
    }
    void InitGame() override
    {
        CHECK(flow.RegisterScene(RunScene::SceneID, [this] {
            auto catalog = std::make_shared<toy::kit::ItemCatalog>(std::vector<toy::kit::ItemDesc>{});
            auto run = std::make_unique<RunScene>(std::make_shared<toy::kit::Inventory>(catalog),
                                                   std::make_shared<toy::kit::QuestProgress>());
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
        CHECK(scene->GetEnvironment() && issues.empty() && scene->Player() && scene->Hud().Text("Goal"));
        tests::CheckCharacterRendering(*scene->Player(), true, 1.01f);
        CHECK(scene->GetAudio().Settings().mode == toy::kit::BGMMode::Stop);
        CHECK(!scene->LayoutBlocked());
    }
    void ProcessInput(const toy::InputState& input) override { flow.ProcessInput(input); }
    void UpdateGame(float dt) override
    {
        flow.Update(.05f);
        ++frame;
        CHECK(frame < 900);
        if (scene->Wave().Remaining() < 2)
        {
            return;
        }
        for (const auto& handle : scene->Wave().Members())
        {
            if (!handle.Resolve()->IsActive())
            {
                return;
            }
        }
        CHECK(scene->Wave().Remaining() == 2);
        for (const auto& member : scene->Wave().Members())
        {
            auto* enemy = member.Resolve();
            tests::CheckCharacterRendering(*enemy, false, 1.f);
            scene->Player()->SetPosition(enemy->GetPosition());
            for (int i = 0; i < 3 && member.Resolve() && !member.Resolve()->IsDefeated(); ++i)
            {
                scene->ProcessInput(toy::InputState::FromPressed({toy::Button::East}));
                scene->Update(.6f);
            }
        }
        CHECK(scene->Wave().Remaining() == 0);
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
        game_entry::ActionRPGFixture::Application project;
        CHECK(project.GetAssetManager()->ResolvePath(toy::Mount::Definitions, {}) == "Game/ActionRPGFixture/KitGear");
    }
    ActionRPGSmoke app;
    if (!app.Initialize())
    {
        return 1;
    }
    app.RunLoop();
    app.Shutdown();
    CHECK(app.frame >= 2);
    std::cout << "ActionRPGSmoke passed\n";
}
