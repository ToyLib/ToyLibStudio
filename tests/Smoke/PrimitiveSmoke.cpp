#include "TestSupport.h"
#include "ToyLib.h"
#include "Asset/Geometry/VertexArray.h"
#include "Render/RenderBackendState.h"
#include "Render/LightingManager.h"
#include "Asset/Geometry/Polygon.h"
#include "Render/RenderQueue.h"

namespace
{
using namespace toy;

struct PrimitiveSmoke final : Application
{
    int frames = 0;
    PrimitiveComponent* ball = nullptr;

    PrimitiveComponent* Add(float x, float y, const Vector3& color)
    {
        auto* actor = GetActorManager()->Create<Actor>();
        actor->SetPosition(Vector3{x, y, 0});
        auto* shape = actor->CreateComponent<PrimitiveComponent>();
        shape->SetColor(color);
        return shape;
    }

    void InitGame() override
    {
        auto* renderer = GetRenderer();
        if (RenderBackendState::Get().IsGL())
            renderer->SetVSync(false);
        renderer->SetViewMatrix(Matrix4::CreateLookAt(Vector3{0, 4, -11}, Vector3{0, 1, 0}, Vector3::UnitY));
        auto light = renderer->GetLightingManager();
        light->SetLightDirection(Vector3{-5, 8, -4}, Vector3::Zero);
        light->SetAmbientColor(Vector3{0.32f, 0.32f, 0.38f});
        light->SetLightDiffuseColor(Vector3{0.85f, 0.85f, 0.85f});
        renderer->SetClearColor(Vector3{0.04f, 0.055f, 0.1f});
        const Vector3 blue{0.3f, 0.65f, 1}, gold{1, 0.6f, 0.1f}, green{0.25f, 1, 0.65f};
        ball = Add(0, 1, blue);
        CHECK(ball->SetSphere(0.8f));
        auto* other = Add(0, 3, gold);
        CHECK(other->SetSphere(0.8f));
        auto shared = ball->GetVertexArray(0);
        CHECK(shared && shared == other->GetVertexArray(0));
        CHECK(ball->GetColor().x != other->GetColor().x);
        CHECK(!ball->SetSphere(-1) && ball->GetVertexArray(0) == shared);
        CHECK(!ball->SetGrid(3, 3, 0, 4) && ball->GetVertexArray(0) == shared);

        RenderQueue queue;
        ball->GatherRenderItems(queue);
        CHECK(queue.Items().size() == 1 && queue.Items().back().type == RenderItemType::Mesh);
        ball->GatherShadowItems(queue);
        CHECK(queue.Items().size() == 2 && queue.Items().back().pass == RenderPass::Shadow);
        ball->SetEnableShadow(false);
        ball->GatherShadowItems(queue);
        CHECK(queue.Items().size() == 2);
        ball->SetEnableShadow(true);
        ball->SetDrawMode(PrimitiveDrawMode::Unlit);
        ball->GatherRenderItems(queue);
        CHECK(queue.Items().size() == 3 && queue.Items().back().type == RenderItemType::UnlitMesh);
        ball->SetDrawMode(PrimitiveDrawMode::Wire);
        ball->GatherRenderItems(queue);
        CHECK(queue.Items().size() == 4 && queue.Items().back().topology == PrimitiveTopology::Lines);
        ball->GatherShadowItems(queue);
        CHECK(queue.Items().size() == 4);
        for (const auto& item : queue.Items())
            CHECK(item.pipeline.IsValid());
        ball->SetDrawMode(PrimitiveDrawMode::Lit);
        CHECK(ball->GetVertexArray(0) == shared);

        other->SetDrawMode(PrimitiveDrawMode::Wire);
        CHECK(Add(-4, 1, gold)->SetCube(1.5f));
        CHECK(Add(-2, 1, green)->SetCapsule(0.55f, 2));
        CHECK(Add(2, 1, gold)->SetCone(0.8f, 2));
        CHECK(Add(4, 1, blue)->SetCylinder(0.65f, 2));
        auto* grid = Add(0, 0, Vector3{0.28f, 0.4f, 0.6f});
        CHECK(grid->SetGrid(12, 6, 12, 6));
        CHECK(grid->GetDrawMode() == PrimitiveDrawMode::Wire);
        auto* ring = Add(-2, 0.02f, gold);
        ring->SetDrawMode(PrimitiveDrawMode::Unlit);
        CHECK(ring->SetRing(0.6f, 0.8f));
        CHECK(Add(2, 0.02f, green)->SetDisk(0.9f));
        auto* floor = Add(0, -0.02f, Vector3{0.15f, 0.2f, 0.3f});
        CHECK(floor->SetPlane(12, 6));
        const auto& face = floor->GetVertexArray(0)->GetPolygons().at(0);
        CHECK(Vector3::Cross(face.b - face.a, face.c - face.a).y < 0);
    }

    void UpdateGame(float) override
    {
        ++frames;
        if (frames == 3)
        {
            CHECK(GetRenderer()->GetDrawCallCount() >= 10);
            CHECK(ball->SetBox(Vector3{1, 1, 1}));
            ball->SetDrawMode(PrimitiveDrawMode::Wire);
        }
        if (frames == 6)
        {
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&quit));
        }
    }
};
}

int main(int argc, char** argv)
{
    if (argc > 1)
        toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    PrimitiveSmoke app;
    CHECK(app.Initialize());
    app.RunLoop();
    app.Shutdown();
    CHECK(app.frames >= 6);
}
