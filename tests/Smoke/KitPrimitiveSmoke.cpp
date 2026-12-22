#include "TestSupport.h"
#include "ToyKit.h"
#include "Render/IRenderer.h"
#include "Render/RenderBackendState.h"

namespace {
using namespace toy;
using namespace toy::kit;

struct Room final : IScene
{
    void DefineWorld() override
    {
        const auto count = GetApp()->GetActorManager()->GetCount();
        CHECK(!AddSphere(Vector3::Zero, -1, Vector3::UnitY));
        CHECK(GetApp()->GetActorManager()->GetCount() == count);
        CHECK(AddSphere(Vector3{-2, 1, 0}, 0.8f, Vector3{0.1f, 0.8f, 1}));
        CHECK(AddCube(Vector3{2, 1, 0}, 1.5f, Vector3{1, 0.6f, 0.1f}));
        SetLayout(ParseSceneLayout(R"({"primitives":[
            {"shape":"Capsule","radius":0.6,"height":2,"position":[0,1,0],
             "mode":"Unlit","color":[0.2,1,0.5],"scale":0.9,"shadow":false},
            {"shape":"Grid","width":10,"depth":6,"xDivisions":10,"zDivisions":6,"position":[0,0,0]},
            {"shape":"Plane","width":10,"depth":6,"position":[0,-0.02,0],"color":[0.2,0.25,0.4]},
            {"shape":"Ring","innerRadius":0.7,"outerRadius":1,"position":[0,0.05,0],"mode":"Wire"},
            {"shape":"Cylinder","radius":0.5,"height":1,"position":[-3.5,0.5,0]},
            {"shape":"Cone","radius":0.5,"height":1,"position":[3.5,0.5,0]}
        ]})"));
    }

    void OnLayoutLoaded() override
    {
        CHECK(UseFixedCamera(Vector3{0, 4, -11}, Vector3{0, 1, 0}));
        CHECK(!GetStage().GetTerrainArea() && !GetStage().GetPlayArea());
        const auto& items = GetSceneLayoutDesc()->primitives;
        const auto* target = FindPreviewTarget(items.front().position);
        CHECK(target && target->get().scale == 0.9f);
        auto* visual = target->actor.Resolve()->GetComponent<PrimitiveComponent>();
        CHECK(visual && visual->GetDrawMode() == PrimitiveDrawMode::Unlit);
        CHECK(!visual->GetEnableShadow() && visual->GetColor() == items.front().color);
    }
};

struct Smoke final : Application
{
    GameFlow flow{this};
    int frames = 0;

    void InitGame() override
    {
        if (RenderBackendState::Get().IsGL()) GetRenderer()->SetVSync(false);
        CHECK(flow.RegisterScene<Room>("Room"));
        CHECK(flow.SetInitialScene("Room"));
        CHECK(!flow.CurrentScene()->LayoutBlocked());
        CHECK(GetActorManager()->ActorsWith<PrimitiveComponent>().size() == 8);
    }

    void UpdateGame(float dt) override
    {
        flow.Update(dt);
        if (++frames == 5)
        {
            CHECK(GetRenderer()->GetDrawCallCount() >= 8);
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&quit));
        }
    }

    void ShutdownGame() override
    {
        flow.Shutdown();
        CHECK(GetActorManager()->ActorsWith<PrimitiveComponent>().empty());
    }
};
}

int main(int argc, char** argv)
{
    if (argc > 1) toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    Smoke app;
    CHECK(app.Initialize());
    app.RunLoop();
    app.Shutdown();
    CHECK(app.frames >= 5);
}
