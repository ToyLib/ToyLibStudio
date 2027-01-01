#include "KitWorld/Object/ObjectJson.h"
#include "../../Game/ProjectData.h"
#include "TestSupport.h"
#include "ToyKit.h"
#include "Physics/ColliderComponent.h"
#include "Physics/ColliderFlags.h"
#include "Asset/AssetManager.h"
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
        SetLayout(ParseSceneLayout(R"({"staticObjects":[
            {"type":"Object/Pillar","position":[0,1,0],"scale":0.9},
            {"type":"Object/Grid","position":[0,0,0]},
            {"type":"Object/Floor","position":[0,-0.02,0]},
            {"type":"Object/Ring","position":[0,0.05,0]},
            {"type":"Object/Cylinder","position":[-3.5,0.5,0]},
            {"type":"Object/Cone","position":[3.5,0.5,0]}
        ]})"));
    }

    void OnLayoutLoaded() override
    {
        CHECK(UseFixedCamera(Vector3{0, 4, -11}, Vector3{0, 1, 0}));
        CHECK(!GetStage().GetTerrainArea() && !GetStage().GetPlayArea());
        const auto& items = GetSceneLayoutDesc()->staticObjects;
        const auto* target = FindPreviewTarget(items.front().position);
        CHECK(target && target->get().scale == 0.9f);
        auto* visual = target->actor.Resolve()->GetComponent<PrimitiveComponent>();
        CHECK(visual && visual->GetDrawMode() == PrimitiveDrawMode::Unlit);
        CHECK(!visual->GetEnableShadow() && visual->GetColor() == Vector3(0.2f,1,0.5f));
        auto* wall = target->actor.Resolve()->GetComponent<ColliderComponent>();
        CHECK(wall && (wall->GetFlags() & C_WALL));
        auto* floor = FindPreviewTarget(items.at(2).position);
        CHECK(floor && (floor->actor.Resolve()->GetComponent<ColliderComponent>()->GetFlags() & C_GROUND));
    }
};

struct Smoke final : Application
{
    GameFlow flow{this};
    std::filesystem::path root;
    int frames = 0;

    void InitGame() override
    {
        if (RenderBackendState::Get().IsGL()) GetRenderer()->SetVSync(false);
        root = std::filesystem::temp_directory_path() / ("KitPrimitive_" + std::to_string(SDL_GetTicksNS()));
        const auto dir = root / "KitGear/Objects";
        std::filesystem::create_directories(dir);
        auto save = [&](std::string id, primitive::Shape shape, PrimitiveDrawMode mode = PrimitiveDrawMode::Lit) {
            ObjectDesc data;
            data.id = id;
            data.primitive = PrimitiveDesc{shape, Vector3{0.2f,1,0.5f}, mode};
            data.wall = id == "Pillar";
            data.ground = id == "Floor";
            data.shadow = !data.wall;
            SaveObject(toy::kit::DefinitionPaths(root, {dir.parent_path(), {}}), dir / (id + ".json"), data, {});
        };
        save("Pillar", primitive::Capsule{.6f,2}, PrimitiveDrawMode::Unlit);
        save("Grid", primitive::Grid{10,6,10,6});
        save("Floor", primitive::Plane{10,6});
        save("Ring", primitive::Ring{.7f,1}, PrimitiveDrawMode::Wire);
        save("Cylinder", primitive::Cylinder{.5f,1});
        save("Cone", primitive::Cone{.5f,1});
        game_entry::ProjectData::Mount(*GetAssetManager(), root);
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
        std::filesystem::remove_all(root);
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
