// Compiled by GraphicsBaseline.py using the same renderer as GameApp.
#include "ToyKit.h"
#include "ToyLib.h"
#include "Render/RenderQueue.h"
#include "Render/RenderBackendState.h"
#include <array>
#include <cstdio>

struct Field final : toy::kit::IScene
{
    using IScene::UseFixedCamera;
    const char* GetSceneID() const override { return "Field"; }
    void DefineWorld() override
    {
        RegisterSceneCapture("FieldMirror").camera.width = 256;
        RegisterSceneCapture("FieldWater");
    }
    void SpawnCharacters() override { SpawnLayoutPlayer("Toby", {}); }
};

// SpriteComponent needs a texture for sizing. Clear only the draw input.
struct WhiteProbe final : toy::SpriteComponent
{
    using SpriteComponent::SpriteComponent;
    void GatherRenderItems(toy::RenderQueue& queue) override
    {
        const auto count = queue.Items().size();
        SpriteComponent::GatherRenderItems(queue);
        if (queue.Items().size() != count+1)
        {
            std::abort();
        }
        queue.Items().back().texture = {};
    }
};

struct Probe final : toy::Application
{
    Field field;
    int frame = 0;
    std::array<std::shared_ptr<toy::Texture>, 32> images;
    std::array<toy::SpriteComponent*, 256> sprites;
    void InitGame() override
    {
        field.Init({this});
        field.UseFixedCamera(Vector3(0, 6, -9), Vector3(0, 1, 0));
        for (unsigned i = 0; i < images.size(); ++i)
        {
            images[i] = std::make_shared<toy::Texture>();
            const unsigned char rgba[] = {static_cast<unsigned char>(i*7), 100,
                                          static_cast<unsigned char>(255-i*7), 255};
            if (!images[i]->CreateFromPixels(rgba, 1, 1, true))
            {
                std::abort();
            }
        }
        for (unsigned i = 0; i < sprites.size(); ++i)
        {
            auto* actor = GetActorManager()->Create<toy::Actor>();
            auto* sprite = actor->CreateComponent<toy::SpriteComponent>(500+i, toy::VisualLayer::UI);
            sprite->SetTexture(images[0]);
            sprite->SetScale(12, 12);
            sprite->SetOffset(Vector3(20+14*(i%32), 20+14*(i/32), 0));
            sprites[i] = sprite;
        }
        auto* white = GetActorManager()->Create<toy::Actor>()->CreateComponent<WhiteProbe>(800, toy::VisualLayer::UI);
        white->SetTexture(images[0]);
        white->SetScale(12, 12);
        white->SetOffset(Vector3(480, 20, 0));
        for (int i=0; i<2; ++i)
        {
            auto* actor = GetActorManager()->Create<toy::Actor>();
            actor->SetPosition(Vector3(2*i-1, 2, 0));
            auto* board = actor->CreateComponent<toy::BillboardComponent>();
            board->SetTexture(images[10+i]);
            board->SetScale(1.f);
            board->SetAlphaMask(i == 0);
            board->SetBlendAdd(i == 1);
        }
    }
    void UpdateGame(float dt) override
    {
        // Inspect the previous completed draw, away from resize events.
        if (frame == 104 || frame == 112 || frame == 120 || frame == 126 || frame == 130)
        {
            const auto& stats = GetRenderer()->GetRenderStats();
            if (stats.captureCount != 2 || stats.capture.drawCallCount != 14 ||
                (stats.shadowDrawCallCount > 0) != (frame != 104))
            {
                std::fprintf(stderr, "Pass mismatch at %d: captures=%u RTT=%u shadow=%u\n",
                             frame, stats.captureCount, stats.capture.drawCallCount, stats.shadowDrawCallCount);
                std::abort();
            }
        }
        ++frame;
        field.Tick(dt);
        if (frame == 51)
        {
            for (unsigned i=0; i<sprites.size(); ++i)
            {
                sprites[i]->SetTexture(images[i == 2 ? 0 : i%images.size()]);
            }
        }
        if (frame == 101)
        {
            GetRenderer()->SetShadowEnabled(false);
        }
        // Exercise both capture targets, shadow reactivation and post targets together.
        if (frame == 105)
        {
            GetRenderer()->SetShadowEnabled(true);
        }
        if (frame >= 106 && frame < 110)
        {
            GetRenderer()->SetPostEffect({{toy::PostEffectType::Sepia}});
        }
        if (frame >= 110 && frame < 128)
        {
            GetRenderer()->SetPostEffect({{toy::PostEffectType::Sepia}, {toy::PostEffectType::CRT}});
        }
        if (frame >= 128)
        {
            GetRenderer()->SetPostEffect({});
        }
        // Reuse a Texture while earlier submissions still reference its previous image.
        if (frame >= 106 && frame < 114)
        {
            const unsigned char rgba[] = {255, static_cast<unsigned char>(frame), 0, 255};
            if (frame % 2 == 0)
            {
                images[0]->Unload();
            }
            if (!images[0]->CreateFromPixels(rgba, 1, 1, true))
            {
                std::abort();
            }
        }
        if (frame == 114 && !SDL_SetWindowSize(GetSDLWindow(), 960, 540))
        {
            std::abort();
        }
        if (frame == 122 && !SDL_SetWindowSize(GetSDLWindow(), 1024, 576))
        {
            std::abort();
        }
        if (frame == 132)
        {
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&quit);
        }
    }
    void ShutdownGame() override
    {
        images.fill(nullptr);
        field.Unload();
    }
};
int main()
{
    toy::RenderBackendState::Get().Set(toy::ParseRenderBackend("VK"));
    Probe app;
    toy::kit::StudioPaths::MountProject(*app.GetAssetManager(), "Game/OniTaiji");
    if (!app.Initialize())
    {
        return 1;
    }
    app.RunLoop();
    app.Shutdown();
    return app.frame >= 132 ? 0 : 2;
}
