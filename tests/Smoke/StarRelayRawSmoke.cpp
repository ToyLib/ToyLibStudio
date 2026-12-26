// ランチャーを経由せず ToyLib だけでリンクし、実際の描画ループを通す。
#include "../../Game/StarRelayRaw/Entry.h"

#include "../Common/TestSupport.h"
#include "ToyLib.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "Graphics/Billboard/NameBoardDistance.h"
#include "Render/RenderQueue.h"
#include "Render/RenderBackendState.h"
#include "Render/LightingManager.h"

namespace game_entry::StarRelayRaw {
// 文字をビルボードとして表示する経路を実際の描画環境で確認する。
static void CheckTextBillboard(Application& app)
{
    using namespace toy;
    auto* renderer = app.GetRenderer();
    const auto oldView = renderer->GetViewMatrix();
    const auto* oldDistance = app.GetNameBoardDistance();
    auto* actor = app.GetActorManager()->Create<Actor>();
    actor->SetScale(2.f);
    auto* text = actor->CreateComponent<TextBillboardComponent>(101);
    text->SetFont(app.GetAssetManager()->GetFont(toy::Mount::Assets, "Font/rounded-mplus-1c-bold.ttf", 40));
    text->SetText("HP 10");
    text->SetScale(.01f);
    text->SetDistanceFade(10, 4);

    RenderQueue queue;
    auto gather = [&](Vector3 eye) {
        renderer->SetViewMatrix(Matrix4::CreateTranslation(eye * -1.f));
        queue.Clear();
        text->GatherRenderItems(queue);
        return queue.Items().size();
    };
    auto alpha = [&] {
        const auto& item = queue.Items().front();
        const auto& payload = queue.GetUnlitQuadPayload(item.payloadIndex);
        CHECK(!payload.useFog && !payload.alphaMask);
        return payload.opacity;
    };
    CHECK(text->GetFacing() == BillboardFacing::ScreenAligned);
    CHECK(gather(Vector3{-6, 0, 0}) == 1 && alpha() == 1.f);
    const auto item = queue.Items().front();
    CHECK(item.type == RenderItemType::UnlitQuad && item.pass == RenderPass::World);
    CHECK(item.layer == VisualLayer::Object3D && item.drawOrder == 101);
    CHECK(item.depthTest && !item.depthWrite && item.blend == BlendMode::Alpha);
    CHECK(item.cull == CullMode::None && item.world.GetZAxis().z > .999f);
    CHECK(actor->GetRotation().w == 1.f);
    const auto texture = text->GetTexture();
    CHECK(texture && std::abs(item.world.GetScale().x - texture->GetWidth() * .02f) < .0001f);
    CHECK(gather(Vector3{0, 8, 0}) == 1 && alpha() == .5f);
    CHECK(queue.Items().front().world.GetZAxis().z > .999f);
    CHECK(gather(Vector3{0, 0, 10}) == 0 && text->GetTexture() == texture);

    // Actor の倍率を含む表示位置を、描画・距離フェード・カリングで共有する。
    text->SetLocalOffset(Vector3::UnitY);
    CHECK(gather(Vector3{0, 10, 0}) == 1 && alpha() == .5f);
    CHECK(queue.Items().front().world.GetTranslation() == Vector3(0, 2, 0));
    Cube bounds;
    CHECK(text->GetCullingBounds(bounds));
    CHECK(((bounds.min + bounds.max) * .5f - Vector3(0, 2, 0)).LengthSq() < 1.e-6f);
    text->SetLocalOffset(Vector3::Zero);

    // 画面中心から外れた文字も、俯瞰・ロール・真上の各視点で水平を保つ。
    for (const auto& view : {
             Matrix4::CreateLookAt(Vector3(3, 4, -4), Vector3(2, 0, 0), Vector3::UnitY),
        Matrix4::CreateLookAt(Vector3(0, 0, -6), Vector3::Zero, Vector3::UnitX),
        Matrix4::CreateLookAt(Vector3(0, 8, 0), Vector3::Zero, Vector3::UnitZ)})
    {
        renderer->SetViewMatrix(view);
        queue.Clear();
        text->GatherRenderItems(queue);
        const auto& world = queue.Items().at(0).world;
        const auto modelView = world * view;
        CHECK(modelView.GetXAxis().x > .9999f && modelView.GetYAxis().y > .9999f);
        CHECK(modelView.GetZAxis().z > .9999f && world.GetTranslation().LengthSq() < 1.e-6f);
        CHECK(std::abs(world.GetScale().y - texture->GetHeight() * .02f) < .0001f);
    }

    text->SetYawOnly(false);
    CHECK(text->GetFacing() == BillboardFacing::CameraFacing && !text->GetYawOnly());
    CHECK(gather(Vector3{-3, 4, 0}) == 1);
    const auto forward = queue.Items().front().world.GetZAxis();
    CHECK(std::abs(forward.x - .6f) < .0001f && std::abs(forward.y + .8f) < .0001f);
    CHECK(gather(Vector3{0, 8, 0}) == 1 && alpha() == .5f);
    const auto vertical = queue.Items().front().world;
    CHECK(vertical.GetZAxis().y < -.999f && vertical.GetXAxis().LengthSq() > .999f);
    CHECK(gather(Vector3::Zero) == 1 && queue.Items().front().world.GetZAxis().z > .999f);

    text->SetYawOnly(true);
    CHECK(text->GetFacing() == BillboardFacing::YAxis && text->GetYawOnly());
    CHECK(gather(Vector3{-3, 4, 0}) == 1 && queue.Items().front().world.GetZAxis().x > .999f);
    CHECK(gather(Vector3{0, 8, 0}) == 1 && queue.Items().front().world.GetZAxis().z > .999f);
    text->SetFacing(BillboardFacing::ScreenAligned);
    CHECK(text->GetTexture() == texture && actor->GetRotation().w == 1.f);

    NameBoardDistance distance{10, 4};
    app.SetNameBoardDistance(&distance);
    text->SetDistanceFade(0, 0, true);
    CHECK(gather(Vector3{0, 0, 8}) == 1 && alpha() == .5f);
    distance.maxDistance = 8;
    CHECK(gather(Vector3{0, 0, 8}) == 0);
    text->SetText("");
    CHECK(gather(Vector3{0, 0, 2}) == 0);
    text->SetText("HP 9");
    CHECK(!text->GetCullingBounds(bounds));
    CHECK(gather(Vector3{0, 0, 2}) == 1 && text->GetTexture() != texture);
    auto* image = actor->CreateComponent<BillboardComponent>();
    CHECK(image->GetFacing() == BillboardFacing::YAxis);
    image->SetTexture(texture);
    image->SetScale(.01f);
    renderer->SetViewMatrix(Matrix4::CreateTranslation(Vector3(6, 0, 0)));
    queue.Clear();
    image->GatherRenderItems(queue);
    CHECK(queue.Items().size() == 1 && actor->GetRotation().w == 1.f);
    CHECK(queue.Items().front().world.GetZAxis().x > .999f);
    CHECK(actor->GetComponent<BillboardComponent>() == text);
    CHECK(!queue.GetUnlitQuadPayload(queue.Items().front().payloadIndex).useFog);
    const auto lights = renderer->GetLightingManager();
    const auto oldSun = lights->GetDirectionalLight();
    const auto oldAmbient = lights->GetAmbientColor();
    DirectionalLight sun;
    sun.LookAt(Vector3::UnitY, Vector3::Zero);
    sun.DiffuseColor = Vector3(.5f, .25f, 0);
    lights->SetDirectionalLight(sun);
    lights->SetAmbientColor(Vector3(.25f, 0, .125f));
    image->SetShading(BillboardComponent::Shading::SimpleLit);
    image->SetEnableFog(true);
    for (float x : {-6.f, 6.f})
    {
        renderer->SetViewMatrix(Matrix4::CreateTranslation(Vector3(x, 0, 0)));
        queue.Clear();
        image->GatherRenderItems(queue);
        const auto& lit = queue.GetUnlitQuadPayload(queue.Items().at(0).payloadIndex);
        CHECK(lit.useFog && lit.tint.x == .75f && lit.tint.y == .25f && lit.tint.z == .125f);
    }
    image->SetAlphaMask(true);
    queue.Clear();
    image->GatherRenderItems(queue);
    const auto& masked = queue.Items().at(0);
    CHECK(masked.depthWrite && masked.blend == BlendMode::Opaque);
    CHECK(queue.GetUnlitQuadPayload(masked.payloadIndex).alphaMask);
    CHECK(gather(Vector3(0, 0, 2)) == 1 && alpha() == 1.f);
    lights->SetDirectionalLight(oldSun);
    lights->SetAmbientColor(oldAmbient);
    app.SetNameBoardDistance(oldDistance);
    renderer->SetViewMatrix(oldView);
    actor->DestroyActor();
}

struct GameplaySmoke
{
    static void Run(Application& app)
    {
        auto tick = [&] {
            constexpr float dt = 1.f / 60;
            app.UpdateGame(dt);
            app.GetActorManager()->Update(dt, app.GetUIStack()->IsGamePaused());
            app.GetActorManager()->Finalize();
        };
        auto walk = [&] {
            app.hero->SetPosition(app.hero->GetPosition() + Vector3(.1f,0,0));
            tick();
            CHECK(app.footsteps->IsPlaying());
        };
        for (int i = 0; i < 30; ++i)
        {
            tick();
        }
        CHECK(!app.master && !app.masterLabel && !app.CanDeliver());
        app.round.Start();
        for (auto* star : app.stars)
        {
            CHECK(!app.master && !app.masterLabel);
            app.hero->SetPosition(star->GetPosition());
            tick();
        }
        CHECK(app.round.AllStarsCollected() && app.master && app.masterLabel);
        CHECK(!app.CanDeliver());
        {
            auto* wizard = app.master->GetComponent<toy::SkeletalMeshComponent>();
            CHECK(wizard);
            const float contour = wizard->GetContourFactor();
            const bool shadow = wizard->GetEnableShadow();
            wizard->SetContourFactor(1.05f);
            wizard->SetEnableShadow(true);
            toy::RenderQueue queue;
            wizard->GatherRenderItems(queue);
            wizard->GatherShadowItems(queue);
            const auto& items = queue.Items();
            const auto& parts = wizard->GetMesh()->SkinParts();
            CHECK(parts.size() == 6 && items.size() == parts.size() * 3);
            const auto& pose = wizard->Animation()->Palette();
            for (size_t i = 0; i < parts.size(); ++i)
            {
                const auto& part = parts[i];
                CHECK(part.paletteOffset + part.paletteCount <= pose.size());
                // 通常描画と輪郭の 2 件ずつに続いて全パーツの影が並ぶ。
                // どのパスも同じ形状と、そのパーツ専用の行列範囲を参照することを確認する。
                for (auto index : {2*i, 2*i + 1, 2*parts.size() + i})
                {
                    CHECK(items[index].geometry.ptr == wizard->GetMesh()->GetVertexArray()[part.meshIndex].get());
                    CHECK(items[index].matrixPalette == pose.data() + part.paletteOffset);
                    CHECK(items[index].paletteCount == part.paletteCount);
                }
            }
            // 残像にはブレンド中の記録時点の姿勢を使い、固定パーツも同じ時刻に揃える。
            auto* owner = app.GetActorManager()->Create<toy::Actor>();
            auto* trail = owner->CreateComponent<toy::SkeletalMeshComponent>();
            trail->SetMesh(wizard->GetMesh());
            trail->SetContourFactor(1.f);
            trail->Animation()->Play(1);
            trail->Animation()->CrossFade(9, 1.f, toy::AnimFlags::Trail);
            trail->OnUpdate(.05f);
            const auto recorded = trail->Animation()->Palette();
            trail->OnUpdate(.05f);
            toy::RenderQueue trailQueue;
            trail->GatherRenderItems(trailQueue);
            const auto& trailItems = trailQueue.Items();
            CHECK(trailItems.size() == parts.size() * 2);
            for (size_t i = 0; i < parts.size(); ++i)
            {
                const auto& part = parts[i];
                const auto& ghost = trailItems[2*i + 1];
                CHECK(ghost.blend == toy::BlendMode::Additive && !ghost.depthWrite);
                CHECK(ghost.geometry.ptr == trailItems[2*i].geometry.ptr);
                CHECK(ghost.matrixPalette && ghost.matrixPalette != trailItems[2*i].matrixPalette);
                CHECK(ghost.paletteCount == part.paletteCount);
                CHECK(part.paletteOffset + part.paletteCount <= recorded.size());
                for (size_t j = 0; j < part.paletteCount; ++j)
                {
                    for (int row = 0; row < 4; ++row)
                    {
                        for (int col = 0; col < 4; ++col)
                        {
                            CHECK(ghost.matrixPalette[j].mat[row][col] ==
                                  recorded[part.paletteOffset + j].mat[row][col]);
                        }
                    }
                }
            }
            owner->DestroyActor();
            wizard->SetContourFactor(contour);
            wizard->SetEnableShadow(shadow);
        }
        const auto master = app.master->GetHandle();
        const auto label = app.masterLabel->GetHandle();
        app.hero->SetPosition(app.master->GetPosition());
        CHECK(app.CanDeliver());
        app.round.elapsed = 6.38891;
        app.round.penalty = 3;
        app.ProcessInput(toy::InputState::FromPressed({toy::Button::A}));
        tick();
        CHECK(app.round.state == Round::State::Clear && app.clearMenu->IsOpen());
        CHECK(app.goal->GetText() == "お届け成功！　記録  9.39 秒");
        app.clearMenu->Decide();
        CHECK(!app.master && !app.masterLabel && !app.CanDeliver() && app.round.collected == 0);
        for (int i = 0; i < 30; ++i) tick();
        CHECK(!master.Resolve() && !label.Resolve());
        CHECK(app.gravity->IsGrounded());
        walk();
        tick();
        CHECK(!app.footsteps->IsPlaying());
        walk();
        app.gravity->Jump();
        tick();
        CHECK(!app.footsteps->IsPlaying() && app.gravity->GetVelocityY() > 0);
        const auto y = app.hero->GetPosition().y;
        app.TogglePause();
        CHECK(app.pauseMenu->GetItemCount() == 2);
        tick();
        CHECK(app.hero->GetPosition().y == y);
        app.pauseMenu->Cancel();
        for (int i = 0; i < 60; ++i)
        {
            tick();
        }
        CHECK(app.gravity->IsGrounded());
        walk();
        app.TogglePause();
        CHECK(!app.footsteps->IsPlaying());
        app.pauseMenu->SetSelectedIndex(1);
        app.pauseMenu->Decide();
        CHECK(!app.GetUIStack()->IsGamePaused() && app.gravity->GetVelocityY() == 0);

        app.round.Start();
        app.round.elapsed = 25;
        tick();
        app.timeoutMenu->Cancel();
        CHECK(app.timeoutMenu->IsOpen());
        app.timeoutMenu->Decide();
        CHECK(app.round.state == Round::State::Ready);
        CHECK(!app.master && !app.masterLabel);
        CHECK(!app.GetUIStack()->IsGamePaused());
    }
};
}

int main(int argc, char** argv)
{
    if (argc > 1)
    {
        toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    }
    game_entry::StarRelayRaw::Application app;
    app.GetAssetManager()->Mount(toy::Mount::Assets, "Game/StarRelayRaw/Assets");
    if (!app.Initialize())
    {
        return 1;
    }
    game_entry::StarRelayRaw::CheckTextBillboard(app);
    game_entry::StarRelayRaw::GameplaySmoke::Run(app);
    auto timer = SDL_AddTimer(1500, [](void*, SDL_TimerID, Uint32) -> Uint32 {
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quit);
        return 0;
    }, nullptr);
    if (timer)
    {
        app.RunLoop();
    }
    app.Shutdown();
    return timer ? 0 : 1;
}
