#include "TestSupport.h"
#include "ToyGen/ToyGen.h"
#include "Asset/Geometry/Polygon.h"
#include "Asset/Geometry/VertexArray.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "Render/IRenderer.h"
#include "Render/RenderBackendState.h"

namespace {

struct ToyGenPrimitiveSmoke final : toygen::App
{
    int frames = 0;

    void InitGame() override
    {
        auto* renderer = GetRenderer();
        if (toy::RenderBackendState::Get().IsGL()) renderer->SetVSync(false);
        renderer->SetViewMatrix(Matrix4::CreateLookAt(Vector3{0, 4, -10}, Vector3::Zero, Vector3::UnitY));

        auto& first = AddSphere(Vector3{-3, 0, 0}, 0.5f);
        auto& second = AddSphere(Vector3{-1.5f, 0, 0}, 0.75f);
        auto* a = first.GetComponent<toy::MeshComponent>();
        auto* b = second.GetComponent<toy::MeshComponent>();
        CHECK(a && b && a->GetVertexArray(0) && a->GetVertexArray(0) == b->GetVertexArray(0));
        CHECK(first.GetScale() == 0.5f && second.GetScale() == 0.75f);

        auto sphere = toygen::MakeSphere();
        CHECK(sphere && sphere->GetNumVerts() == 65 * 33);
        CHECK(sphere->GetNumIndices() == 64 * 62 * 3);
        auto box = toygen::MakeBox(Vector3{1, 2, 1});
        CHECK(box && box->GetNumIndices() == 36);
        auto ring = toygen::MakeRing(0.6f, 1);
        CHECK(ring && ring->GetNumIndices() == 64 * 6);
        auto disk = toygen::MakeRing(0, 1);
        CHECK(disk && disk->GetNumIndices() == 64 * 3);
        CHECK(!toygen::MakeBox(Vector3::Zero) && !toygen::MakeRing(1, 1));
        const Vector3 points[] = {Vector3::Zero, Vector3::UnitX, Vector3::UnitY};
        CHECK(!toygen::MakeFlatMesh(std::span(points).first(2)));
        auto flat = toygen::MakeFlatMesh(points);
        CHECK(flat && flat->GetNumIndices() == 3);
        const auto& face = flat->GetPolygons().at(0);
        CHECK(Vector3::Cross(face.b - face.a, face.c - face.a).z < 0);
        AddVisualObject(Vector3::Zero, 0.5f, sphere);
        AddVisualObject(Vector3{1.5f, 0, 0}, 1, box);
        AddVisualObject(Vector3{3, 0, 0}, 1, ring, {.lit = false});
        AddVisualObject(Vector3{0, -1, 0}, 1, disk, {.lit = false});
        AddVisualObject(Vector3{0, 1, 0}, 1, flat, {.lit = false});
    }

    void UpdateGame(float) override
    {
        if (++frames == 4)
        {
            CHECK(GetRenderer()->GetDrawCallCount() >= 7);
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&quit));
        }
    }
};

} // namespace

int main(int argc, char** argv)
{
    if (argc > 1) toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    ToyGenPrimitiveSmoke app;
    CHECK(app.Initialize());
    app.RunLoop();
    app.Shutdown();
    CHECK(app.frames >= 4);
}
