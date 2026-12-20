#include <chrono>
#include "KitStudio/TerrainAsset.h"
#include "../../ToyKitGear/src/GearEditor/Layout/TerrainEditor.h"
#include "../../tools/Studio/TerrainDesigner/TerrainPick.h"
#include "Asset/Geometry/Mesh.h"
#include "Asset/Geometry/VertexArray.h"
#include "Asset/Geometry/Polygon.h"
#include "Physics/PhysicsQueries.h"
#include "../../ToyKitGear/src/GearDebug/CameraDiagram.h"
#include "TestSupport.h"
#include "TestBody.h"
#include "KitStudio/StudioPaths.h"
#include "KitObject/SceneCaptureData.h"
#include "KitScene/IScene.h"
#include "KitCore/GameFlow.h"
#include "../../ToyKitGear/src/GearEditor/Layout/LayoutDraft.h"
#include "../../ToyKitGear/src/GearEditor/Layout/LayoutOverview.h"
#include "KitCharacter/CharacterFactory.h"
#include <fstream>
#include <filesystem>
#include "Utils/JsonHelper.h"

namespace tests {
namespace {
using namespace toy::kit;

void CameraDiagramProjection()
{
    using toy::monitor::CameraDiagram;
    auto projection = Matrix4::CreatePerspectiveFOV(Math::ToRadians(90.f), 2, 1, 1, 100);
    const auto view = CameraDiagram::Make(Matrix4::Identity, projection, 8.f);
    CHECK(view && view->perspective && view->depth == 10.f);
    CHECK(std::abs(view->verticalFov - 90.f) < .001f);
    CHECK(std::abs(view->horizontalFov - 126.87f) < .01f);
    CHECK((view->corners[7] - Vector3(20, 10, 10)).Length() < .001f);
    projection.mat[2][0] = .5f;
    const auto shifted = CameraDiagram::Make(Matrix4::Identity, projection, 8.f);
    CHECK(shifted && std::abs(shifted->corners[7].x - 10.f) < .001f);
    for (float y : {-8.f, 8.f})
    {
        auto world = Matrix4::CreateLookAt(Vector3(0,y,0), Vector3::Zero, Vector3::UnitZ);
        world.Invert();
        const auto side = CameraDiagram::Make(world, Matrix4::CreateOrtho(6,4,1,100), 8.f);
        CHECK(side && !side->perspective && side->heading == Vector3::UnitZ);
        CHECK(side->Project(side->eye, true).y == y);
        CHECK(std::abs(side->Project(side->corners[7], false).x) == 3.f);
        CHECK(std::abs(side->Project(side->corners[7], true).y + y*.25f) < .001f);
    }
}

void CaptureAssets()
{
    namespace fs = std::filesystem;
    auto root = fs::temp_directory_path() / ("CaptureAssets_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(root);
    const auto repo = fs::path(__FILE__).parent_path().parent_path().parent_path();
    for (const auto* folder : {"ToyKit/Assets/Templates/Captures", "Game/OniTaiji/Studio/Captures"})
    {
        for (const auto& entry : fs::directory_iterator(repo / folder))
        {
            if (entry.path().extension() != ".json")
            {
                continue;
            }
            const auto definition = ReadCapture(entry.path());
            const auto source = nlohmann::json::parse(std::ifstream(entry.path())).flatten();
            const auto saved = nlohmann::json::parse(CaptureJson(definition)).flatten();
            CHECK(source.size() == saved.size());
            for (const auto& [key, value] : source.items())
            {
                CHECK(saved.contains(key));
                if (value.is_number_float())
                {
                    CHECK(value.get<float>() == saved.at(key).get<float>());
                }
                else
                {
                    CHECK(value == saved.at(key));
                }
            }
        }
    }
    auto file = root / "Monitor.json";
    SceneCaptureData d;
    d.id = "Monitor";
    d.mode = toy::CaptureMode::Fixed;
    d.surface = false;
    d.attachment.mode = CaptureMount::FollowActor;
    d.attachment.position = Vector3(0, 3, 0);
    d.attachment.rotation = Vector3(0, 180, 0);
    d.attachment.hideTarget = true;
    d.tint = Vector3(.2f, .5f, .8f);
    d.scanlineStrength = .35f;
    d.camera.width = 320;
    d.camera.height = 240;
    SaveCapture(file, d);
    auto baseline = CaptureJson(ReadCapture(file));
    CHECK(baseline == CaptureJson(d));
    d.camera.updateHz = 0;
    SaveCapture(file, d, baseline);
    CHECK(ReadCapture(file).camera.updateHz == 0);
    bool conflict = false;
    try
    {
        SaveCapture(file, d, baseline);
    }
    catch (const std::runtime_error&)
    {
        conflict = true;
    }
    CHECK(conflict);
    auto badTint = d;
    badTint.tint.y = 1.5f;
    bool rejected = false;
    try
    {
        SaveCapture(file, badTint, CaptureJson(d));
    }
    catch (const std::invalid_argument&)
    {
        rejected = true;
    }
    CHECK(rejected && ReadCapture(file).tint == d.tint);
    d.camera.width = 0;
    bool invalid = false;
    try
    {
        SaveCapture(file, d, CaptureJson(ReadCapture(file)));
    }
    catch (const std::invalid_argument&)
    {
        invalid = true;
    }
    CHECK(invalid && ReadCapture(file).camera.width == 320);
    for (const auto* key : {"tint", "scanlineStrength", "bone", "followPosition", "followRotation", "followScale", "hideTarget"})
    {
        auto incomplete = nlohmann::json::parse(baseline);
        auto& section = incomplete.at("surface").contains(key) ? incomplete.at("surface") : incomplete.at("attachment");
        CHECK(section.erase(key) == 1);
        std::ofstream(file) << incomplete.dump();
        bool missing = false;
        try
        {
            ReadCapture(file);
        }
        catch (const nlohmann::json::out_of_range&)
        {
            missing = true;
        }
        CHECK(missing);
    }
    fs::remove_all(root);

    auto layout = nlohmann::json::parse(R"({"staticObjects":[
        {"type":"Capture/Monitor","captureId":"North","worldSurface":false,"position":[0,2,0]},
        {"type":"Capture/Monitor","captureId":"South","position":[0,2,4]}]})");
    std::string error;
    auto scene = ParseSceneLayout("Layout.json", layout.dump(), error);
    CHECK(scene && scene->staticObjects.at(1).captureId == "South");
    CHECK(scene->staticObjects.at(0).worldSurface == false && !scene->staticObjects.at(1).worldSurface.has_value());
    layout["staticObjects"][0]["captureTarget"] = "Guide";
    CHECK(!ParseSceneLayout("Layout.json", layout.dump(), error));
    layout["npcs"] = nlohmann::json::parse(R"([{"type":"Wizard","targetId":"Guide","position":[0,0,0]}])");
    CHECK(ParseSceneLayout("Layout.json", layout.dump(), error));
    layout["staticObjects"][1]["captureId"] = "North";
    CHECK(!ParseSceneLayout("Layout.json", layout.dump(), error));
}

void CapturePoses()
{
    toy::Actor camera(nullptr);
    camera.SetPosition(Vector3(0, 4, 5));
    MountedCapture mount(&camera);
    auto target = std::make_unique<toy::Actor>(nullptr);
    target->SetPosition(Vector3(2, 0, 3));
    target->SetRotation(Quaternion(Vector3::UnitY, Math::ToRadians(90.f)));
    target->SetScale(2);
    auto& a = mount.attachment;
    a.mode = CaptureMount::FollowActor;
    a.position = Vector3(0, 3, 0);
    a.rotation = Vector3(0, 180, 0);
    mount.Bind(target->GetHandle());
    CHECK(camera.GetPosition() == Vector3(2, 3, 3));
    CHECK((camera.GetForward() + target->GetForward()).LengthSq() < .0001f);
    a.followScale = true;
    a.followRotation = false;
    a.rotation = Vector3::Zero;
    CHECK(mount.ApplyPose() && camera.GetScale() == 2 && camera.GetPosition().y == 6);
    CHECK(camera.GetForward() == Vector3::UnitZ);
    a.followPosition = false;
    CHECK(mount.ApplyPose() && camera.GetPosition() == Vector3(0, 10, 5));
    a.mode = CaptureMount::LookAt;
    a.position = Vector3::Zero;
    CHECK(mount.ApplyPose() && camera.GetPosition() == Vector3(0, 4, 5));
    CHECK((camera.GetForward() - Vector3::Normalize(camera.GetPosition() - target->GetPosition())).LengthSq() < .0001f);
    target->SetPosition(Vector3(0, 0, 5));
    CHECK(mount.ApplyPose() && (camera.GetForward() - Vector3::UnitY).LengthSq() < .0001f);
    a.mode = CaptureMount::FollowBone;
    CHECK(!mount.ApplyPose());
    a.mode = CaptureMount::FollowActor;
    target.reset();
    CHECK(!mount.ApplyPose());
}

void SceneCharacterLifecycle()
{
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("SceneCharacters_" + std::to_string(SDL_GetTicksNS()));
    const auto dir = root / "Studio/Scenes/Town";
    fs::create_directories(dir);
    std::ofstream(dir / "Layout.json") << R"({
        "npcs":[{"type":"Guide","position":[-3,0,0]}, {"type":"Guide","position":[3,0,0]},
                {"type":"Ally","position":[4,0,0]}],
        "companions":[{"type":"Ally","position":[5,0,0]}]
    })";

    struct Counter : IBehavior
    {
        int updates = 0;
        void OnUpdate(Prefab&, float) override { ++updates; }
    };
    struct Town : IScene
    {
        std::unique_ptr<Body> player;
        TargetHandle guide;
        int spawned = 0;
        int visits = 0;
        bool ready = false;
        using IScene::CurrentInteraction;
        using IScene::ProcessPlayerInput;
        Counter* counter = nullptr;
        std::vector<float> allies;
        const char* GetSceneID() const override { return "Town"; }
        void DefineWorld() override
        {
            RegisterNPC("Guide", [this](toy::Application* app, const Vector3&, Prefab* target) {
                CHECK(target && target == player.get());
                auto behavior = std::make_unique<Counter>();
                counter = behavior.get();
                auto agent = std::make_unique<Agent<Body>>(app, std::move(behavior));
                guide = agent->GetBody().GetTargetHandle();
                return agent;
            });
            RegisterCompanion("Ally", [this](const ScenePlacement& item) { allies.push_back(item.position.x); });
            RegisterNPCInteraction("Guide", {
                .radius = 1.f, .prompt = "Visit",
                .available = [this] { return ready; },
                .onInteract = [this] { ++visits; }
            });
        }
        void SpawnCharacters() override
        {
            player = std::make_unique<Body>(*GetApp());
            SetCharacterPlayer(*player);
            OnNPCSpawned("Guide", [this](Prefab& body) {
                CHECK(&body == guide.Resolve() && std::abs(body.GetPosition().x) == 3);
                ++spawned;
            });
        }
        void UnloadScene() override
        {
            CHECK(!guide.Resolve());
            player.reset();
        }
    };
    toy::Application app;
    app.GetAssetManager()->Mount(toy::Mount::Assets, root.string());
    Town scene;
    scene.Init({&app});
    CHECK(scene.guide.Resolve() && scene.guide.Resolve()->GetPosition().x == 3);
    CHECK(scene.allies == std::vector<float>({5}));
    const auto original = scene.guide;
    scene.Tick(0.1f);
    scene.RefreshCharacters();
    scene.Tick(0.1f);
    CHECK(original.Resolve() && original.Resolve() == scene.guide.Resolve());
    CHECK(scene.counter->updates == 2 && scene.spawned == 2);
    CHECK(!scene.CurrentInteraction());
    scene.player->SetPosition(Vector3(-3,0,0));
    scene.ProcessPlayerInput({}, true);
    CHECK(scene.visits == 0 && !scene.CurrentInteraction());
    scene.ready = true;
    CHECK(scene.CurrentInteraction() && scene.CurrentInteraction()->prompt == "Visit");
    scene.ProcessPlayerInput({}, true);
    scene.player->SetPosition(Vector3(3,0,0));
    scene.ProcessPlayerInput({}, true);
    CHECK(scene.visits == 2);
    scene.guide.Resolve()->Despawn();
    CHECK(!scene.CurrentInteraction());
    scene.Unload();
    CHECK(!original.Resolve());
    fs::remove_all(root);
}

void LayoutTopSurface()
{
    namespace fs = std::filesystem;
    const auto assets = fs::temp_directory_path() / ("ToyKitTop_" + std::to_string(SDL_GetTicksNS()));
    const auto dir = assets / "Studio/Scenes/Top";
    fs::create_directories(dir);
    std::ofstream(dir / "Layout.json") << R"({
        "nameBoard":{"maxDistance":30,"fadeDistance":5},
        "playArea":{"min":[-16,-9],"max":[16,9]},
        "markers":[{"id":"Eye","position":[0,5,1]}, {"id":"Target","position":[1,2,3]}],
        "player":{"position":[1,-10,1],"onTop":true},
        "staticObjects":[
            {"type":"Box","position":[1,-30,1],"onTop":true},
            {"type":"Box","position":[1,4,1]},
            {"type":"Wall","position":[1,20,1]}
        ],
        "npcs":[{"type":"Guide","position":[1,12,1]},
                {"type":"Guide","position":[40,9,40],"onTop":true},
                {"type":"Guide","position":[4,-3,1],"onTop":true}],
        "spawners":[{"type":"Scout","respawnDelaySec":1,"points":[{"position":[1,0,1],"onTop":true}]}]
    })";
    struct Scene : IScene
    {
        const char* GetSceneID() const override { return "Top"; }
        using IScene::UseFixedCamera;
        void DefineWorld() override
        {
            auto box = [this](const ScenePlacement& item) {
                auto* actor = CreateActor<toy::Actor>();
                actor->SetPosition(item.position);
                auto* c = actor->CreateComponent<toy::ColliderComponent>();
                c->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-1,-1,-1), Vector3(1,1,1));
                c->SetFlags(item.type == "Box" ? toy::C_GROUND : toy::C_WALL);
                c->SetEnabled(true);
                BindPreview(item.position, actor);
            };
            RegisterStaticObject("Box", box);
            RegisterStaticObject("Wall", box);
            RegisterNPC("Guide", [](const ScenePlacement&) {});
            RegisterEnemy("Scout", [](const SpawnerDesc& d) { CHECK(d.points.front().onTop == true); });
        }
    };
    toy::Application app;
    app.GetAssetManager()->Mount(toy::Mount::Assets, assets.string());
    app.GetPhysWorld()->Terrain().SetPolygons({toy::Polygon{Vector3(0,2,0),Vector3(0,2,10),Vector3(10,2,0)}});
    Scene scene;
    scene.Init({&app});
    auto* layout = scene.GetSceneDesc();
    CHECK(layout && layout->staticObjects[0].position.y == 6);
    CHECK(layout->player->position.y == 7);
    CHECK(scene.GetPlayArea() && scene.GetPlayArea()->min == Vector3(-16,0,-9));
    CHECK(scene.GetPlayArea()->max == Vector3(16,0,9));
    const auto& stage = scene.GetStage();
    CHECK(!stage.GetTerrainArea() && stage.GetPlayArea()->max == Vector3(16,0,9));
    CHECK(app.GetNameBoardDistance() && app.GetNameBoardDistance()->maxDistance == 30);
    CHECK(stage.TerrainPoint(1,1,1) == Vector3(1,3,1));
    CHECK(scene.TerrainPoint(1,1,1) == Vector3(1,3,1));
    auto missing = Vector3(40,8,40);
    CHECK(!scene.SnapToTerrain(missing) && missing.y == 8);
    CHECK(scene.TerrainPoint(40,40,1).y == 1);
    CHECK(scene.UseFixedCamera("Eye", "Target"));
    auto* camera = app.GetCameraManager()->GetActiveCamera();
    CHECK(camera && camera->GetCameraPosition() == Vector3(0,5,1));
    CHECK(!scene.UseFixedCamera("Eye", "Eye") && !scene.UseFixedCamera("Missing", "Target"));
    CHECK(scene.UseFixedCamera(Vector3(1,2,3), Vector3::Zero));
    CHECK(app.GetCameraManager()->GetActiveCamera() == camera && camera->GetCameraTarget() == Vector3::Zero);
    LayoutDraft areaDraft(*layout);
    areaDraft.playArea->min.x = 16;
    CHECK(!SaveSceneLayout(*layout, areaDraft.Serialize().dump()));
    areaDraft.playArea.reset();
    CHECK(!areaDraft.Serialize().contains("playArea"));
    CHECK(layout->npcs[0].position.y == 12 && layout->npcs[1].position.y == 9 && layout->npcs[2].position.y == 2);
    auto p = layout->staticObjects[0].position;
    CHECK(scene.SnapToTop(p, &layout->staticObjects[0].position) && p.y == 6);
    auto saved = LayoutDraft(*layout).Serialize();
    CHECK(saved["player"]["position"][1] == -10 && saved["player"]["onTop"] == true);
    CHECK(saved["staticObjects"][0]["position"][1] == -30);
    scene.Unload();
    CHECK(!stage.GetPlayArea() && !app.GetNameBoardDistance());
    // シーン外で登録された地形は解除しない。
    toy::GroundHit hit;
    CHECK(app.GetPhysWorld()->Terrain().HighestAt(Vector3(1,1,1), hit) && hit.y == 2);
    fs::remove_all(assets);
}

void DistantTerrain()
{
    toy::PhysWorld world;
    const auto patch = [](float origin, float y) {
        return toy::Polygon{Vector3(origin, y, origin), Vector3(origin, y, origin + 10),
                            Vector3(origin + 10, y, origin)};
    };
    // 平面の下から進入しても、足元の地形を見落とさない。
    world.Terrain().SetPolygons({patch(0, -3), patch(0, 0)});
    toy::GroundHit floor;
    CHECK(world.Terrain().HighestAt(Vector3(1,-1,1), floor) && floor.y == 0);
    CHECK(world.Ground().SweepDown(-1, -4, 1, 1, {.anyOf = toy::C_GROUND}, floor, nullptr) && floor.y == -3);
    CHECK(world.Ground().RayDown(Vector3(1,-1,1), 3, {.anyOf = toy::C_GROUND}, floor) && floor.y == -3);
    CHECK(!world.Ground().RayDown(Vector3(1,-1,1), 1, {.anyOf = toy::C_GROUND}, floor));
    CHECK(world.Ground().SweepDown(1, -4, 1, 1, {.anyOf = toy::C_GROUND}, floor, nullptr) && floor.y == 0);

    world.Terrain().SetPolygons({patch(0, 1), patch(1000000, 2)});
    toy::GroundHit hit;
    CHECK(world.Terrain().HighestAt(Vector3(1, 10, 1), hit) && hit.y == 1);
    CHECK(!world.Terrain().HighestAt(Vector3(500000, 10, 500000), hit));
    CHECK(world.Terrain().HighestAt(Vector3(1000001, 10, 1000001), hit) && hit.y == 2);
}

// シーン設定から参照するアセットが、プロジェクト内の正しい場所に解決されることを確認する。
void SceneSettingsPaths()
{
    namespace fs = std::filesystem;
    CHECK(SceneDirectory("Snow_2") == "Scenes/Snow_2/");
    CHECK(SceneDirectory("").empty());
    CHECK(SceneDirectory("../Field").empty());
    CHECK(SceneDirectory("A/B").empty());

    struct Stage final : IScene
    {
        const char* GetSceneID() const override { return "Stage"; }
        int phase = 0;
        void DefineWorld() override
        {
            CHECK(!GetSceneDesc());
            CHECK(!Markers().Find("Eye") && Markers().Group("Town").empty());
            CHECK(Markers().Routes("Spikes").empty());
            RegisterStaticObject("Tree", [this](const ScenePlacement&) { CHECK(phase++ == 0); });
        }
        mutable int checks = 0;
        void ValidateLayout(const SceneDesc&, SceneDiagnostics&) const override { ++checks; }
        void OnLayoutLoaded() override
        {
            CHECK(checks == 1);
            CHECK(GetSceneDesc());
            CHECK(phase == (GetSceneDesc()->newLayout ? 0 : 1));
            phase = 2;
        }
        void SpawnCharacters() override { CHECK(phase++ == 2); }
        void Restart() { RequestChange(std::make_unique<Stage>()); }
    };
    const auto root = fs::temp_directory_path() / ("ToyKitSceneTest_" + std::to_string(SDL_GetTicksNS()));
    CHECK(fs::create_directory(root));
    toy::Application app;
    app.GetAssetManager()->Mount(toy::Mount::Assets, root.string());
    const auto path = root / "Scenes" / "Stage" / "Layout.json";
    Stage first;
    first.Init({&app});
    const auto* draft = first.GetSceneDesc();
    CHECK(draft && draft->newLayout && !fs::exists(path));
    CHECK(first.phase == 3);
    first.ReloadHud();
    CHECK(first.checks == 1 && !first.LayoutBlocked());
    CHECK(!first.FindMarker("Eye"));
    LayoutDraft markers(*draft);
    CHECK(!markers.Serialize().contains("markers"));
    markers.Add(LayoutDraft::Marker, {});
    markers.Current().Move(Vector3(1, 4.5f, -3));
    markers.Current().data["id"] = "Eye";
    markers.Current().data["yaw"] = 90;
    markers.Duplicate();
    CHECK(markers.Current().data.at("id") != "Eye");
    markers.Current().data["id"] = "Eye";
    CHECK(!SaveSceneLayout(*draft, markers.Serialize().dump()));
    markers.Current().data["id"] = "  ";
    CHECK(!SaveSceneLayout(*draft, markers.Serialize().dump()));
    markers.Delete();
    auto json = markers.Serialize();
    CHECK(json.at("markers").size() == 1);
    auto& points = json["markers"];
    points[0]["group"] = "Spikes";
    points[0]["route"] = {{"to", "StartPoint"}, {"period", 4.5}, {"phase", 90}};
    CHECK(!SaveSceneLayout(*draft, json.dump())); // missing destination
    const auto invalidDraft = json.dump();
    first.Hud().Bind("Life", HudSlotType::Gauge, {}, [](const auto&, const auto&) {});
    auto hudDraft = ParseHudLayout(R"({"version":1,"id":"Stage","slots":[
        {"id":"Life","type":"Text","layout":{"size":[100,20]}}]})");
    const auto issues = first.CheckScene(&invalidDraft, &hudDraft);
    CHECK(issues.size() == 2);
    CHECK(issues[0].find("Layout.json") != std::string::npos && issues[0].find("Eye") != std::string::npos);
    CHECK(issues[1].find("Stage.json [Life] expected Gauge, got Text") != std::string::npos);
    CHECK(first.CheckScene().empty() && !fs::exists(path));
    points.push_back({{"id", "StartPoint"}, {"position", {0,0,0}}});
    auto invalidRoute = json;
    auto& route = invalidRoute["markers"][0]["route"];
    route["to"] = "Eye";
    CHECK(!SaveSceneLayout(*draft, invalidRoute.dump()));
    route["to"] = "StartPoint";
    route["period"] = 0;
    CHECK(!SaveSceneLayout(*draft, invalidRoute.dump()));
    route["period"] = 4;
    route["phase"] = true;
    CHECK(!SaveSceneLayout(*draft, invalidRoute.dump()));
    json["npcs"] = {{{"type", "Guide"}, {"position", {0,0,0}}, {"patrolGroup", "Town"}, {"patrolSpeed", 3}}};
    points.push_back({{"id", "Gate"}, {"group", "Town"}, {"position", {3,0,1}}, {"wait", .5}});
    CHECK(!SaveSceneLayout(*draft, json.dump()));
    points.push_back({{"id", "House"}, {"group", "Town"}, {"position", {1,0,1}}});
    json["player"] = {{"position", {1,2,3}}};
    json["staticObjects"] = {{{"type", "Tree"}, {"position", {0,0,0}}}};
    CHECK(SaveSceneLayout(*draft, json.dump()));
    CHECK(!SaveSceneLayout(*draft, "{}"));
    std::unique_ptr<IScene> next;
    first.SetRequestChange([&](std::unique_ptr<IScene> scene) { next = std::move(scene); });
    first.Restart();
    CHECK(next && next->CanEditorReload());
    auto again = next->CreateEditorReload();
    CHECK(again && again->CanEditorReload());
    CHECK(dynamic_cast<Stage*>(again->CreateEditorReload().get()));
    first.Unload();

    Stage second;
    second.Init({&app});
    const auto* loaded = second.GetSceneDesc();
    CHECK(loaded && !loaded->newLayout && loaded->player);
    CHECK(second.phase == 3);
    const auto* eye = second.FindMarker("Eye");
    CHECK(eye && eye->position == Vector3(1, 4.5f, -3) && eye->yaw == 90);
    CHECK(eye->group == "Spikes" && eye->route && eye->route->to == "StartPoint");
    CHECK(eye->route->period == 4.5f && eye->route->phase == 90);
    const auto* start = second.FindMarker("StartPoint");
    CHECK(start && start->group.empty() && !start->route);
    const auto markerView = second.Markers();
    CHECK(markerView.Find("Eye") == eye && markerView.Destination(*eye) == start);
    CHECK(!markerView.Destination(*start) && markerView.Group("").empty());
    CHECK(markerView.Group("town").empty() && markerView.Routes("Town").empty());
    const auto routes = markerView.Routes("Spikes");
    CHECK(routes.size() == 1 && routes.front().start == eye->position && routes.front().end == start->position);
    CHECK(routes.front().period == 4.5f && routes.front().phase == 90.f);
    std::vector<std::string> order;
    for (const auto& marker : second.Markers().Group("Town"))
    {
        order.push_back(marker.id);
    }
    CHECK(order == std::vector<std::string>({"Gate", "House"}));
    SceneDesc edited;
    edited.markers = {*eye, *start};
    edited.markers.front().route->to = "Missing";
    CHECK(edited.Markers().Routes("Spikes").empty());
    edited.markers.front().route->to = "Eye";
    CHECK(!edited.Markers().Destination(edited.markers.front()));
    CHECK(loaded->npcs.size() == 1 && loaded->npcs[0].patrolGroup == "Town" && loaded->npcs[0].patrolSpeed == 3);
    CHECK(second.FindMarker("Gate")->wait == .5f);
    CHECK(!second.FindMarker("Missing"));
    LayoutDraft reloaded(*loaded);
    CHECK(reloaded.Serialize() == json);
    const auto patrols = reloaded.PatrolGroups(LayoutDraft::PatrolFilter::Assigned);
    CHECK(patrols.size() == 1 && patrols.at("Town") == std::vector<Vector3>({Vector3(3,0,1), Vector3(1,0,1)}));
    for (auto& group : reloaded.groups)
    {
        if (group.kind != LayoutDraft::Marker)
        {
            continue;
        }
        group.rows.back().Move(Vector3(7,0,1));
        CHECK(reloaded.PatrolGroups().at("Town").back() == Vector3(7,0,1));
        group.rows.back().data["group"] = "Spikes";
        CHECK(reloaded.PatrolGroups().contains("Spikes"));
        CHECK(reloaded.PatrolGroups(LayoutDraft::PatrolFilter::Assigned).empty());
    }
    CHECK(second.FindMarker("House")->position == Vector3(1,0,1));
    CHECK(!SaveSceneLayout(*loaded, R"({"markers":[{"id":"A","position":[0,1]}]})"));
    CHECK(!SaveSceneLayout(*loaded, R"({"markers":[{"id":"A","position":[0,1,2],"yaw":true}]})"));
    CHECK(!SaveSceneLayout(*loaded, R"({"ground":{"model":"Terrain/A.glb"}})"));
    CHECK(!SaveSceneLayout(*loaded, R"({"npcs":[{"type":"Guide","position":[0,0,0],"repeat":{"count":2,"offset":[1,0,0]}}]})"));
    CHECK(!SaveSceneLayout(*loaded, R"({"spawners":[{"type":"Scout","points":[{"position":[0,0,0]}]}]})"));
    CHECK(loaded->player->position == Vector3(1, 2, 3) && loaded->player->type.empty());
    CHECK(!SaveSceneLayout(*loaded, R"({"player":{"type":"../Hero","position":[1,2,3]}})"));
    CHECK(!SaveSceneLayout(*loaded, R"({"player":{"type":"","position":[1,2,3]}})"));
    CHECK(loaded->grounds.empty());
    CHECK(!SaveSceneLayout(*loaded, R"({"ground":[{"model":"../bad.glb"}]})"));
    CHECK(!SaveSceneLayout(*loaded, R"({"ground":[{"model":"x.glb","scale":[1,0,1]}]})"));
    CHECK(!SaveSceneLayout(*loaded, R"({"ground":[{"model":"x.glb","playArea":"Unknown"}]})"));
    CHECK(!SaveSceneLayout(*loaded, R"({"ground":[{"planeSize":0}]})"));
    CHECK(!SaveSceneLayout(*loaded, R"({"ground":[{"planeSize":5,"model":"x.glb"}]})"));
    CHECK(!SaveSceneLayout(*loaded, R"({"ground":[{"planeSize":5,"color":[0,1]}]})"));
    CHECK(SaveSceneLayout(*loaded, R"({"ground":[{"model":"Terrain/A.glb","tag":"keep"}]})"));
    const auto single = LoadSceneDesc(path.string());
    CHECK(single && single->grounds.size() == 1);
    const auto& ground = single->grounds.front();
    CHECK(ground.collision && ground.autoPlayArea && ground.axisScale == Vector3(1, 1, 1));
    LayoutDraft edit(*single);
    edit.background2D = {true, "Studio/Textures/Sky.png", BackgroundFit::Contain};
    edit.grounds.push_back({{"model", "Terrain/B.glb"}, {"position", {1, 2, 3}},
                            {"rotation", {0, 90, 0}}, {"scale", {2, 3, 4}},
                            {"collision", false}, {"playArea", "None"}});
    CHECK(SaveSceneLayout(*single, edit.Serialize().dump()));
    const auto multiple = LoadSceneDesc(path.string());
    CHECK(multiple && multiple->grounds.size() == 2);
    CHECK(multiple->background2D == edit.background2D);
    const auto& extra = multiple->grounds.back();
    CHECK(!extra.collision && !extra.autoPlayArea);
    CHECK(extra.position == Vector3(1, 2, 3) && extra.axisScale == Vector3(2, 3, 4));
    CHECK(std::abs(extra.rotation.y - 0.707107f) < 0.0001f);
    LayoutDraft restored(*multiple);
    restored.grounds.pop_back();
    restored.grounds.push_back({{"planeSize", 80}, {"color", {0.25, 0.5, 1}},
                                {"position", {2,-3,4}}, {"playArea", "None"}});
    CHECK(SaveSceneLayout(*multiple, restored.Serialize().dump()));
    const auto mixed = LoadSceneDesc(path.string());
    CHECK(mixed && mixed->grounds.size() == 2 && !mixed->grounds.front().planeSize);
    const auto& plane = mixed->grounds.back();
    CHECK(plane.planeSize == 80 && plane.position == Vector3(2,-3,4));
    CHECK(plane.planeColor == Vector3(.25f,.5f,1) && plane.collision && !plane.autoPlayArea);
    restored.grounds.back() = {{"planeSize", 2000}, {"ocean", true}};
    CHECK(SaveSceneLayout(*mixed, restored.Serialize().dump()));
    const auto sea = LoadSceneDesc(path.string());
    CHECK(sea && sea->grounds.size() == 2);
    const auto& ocean = sea->grounds.back();
    CHECK(ocean.ocean && !ocean.collision && !ocean.autoPlayArea);
    CHECK(!SaveSceneLayout(*sea, R"({"ground":[{"model":"x.glb","ocean":true}]})"));
    CHECK(!ocean.oceanSettings.shore.depthColor && !ocean.oceanSettings.shore.foamEnabled);
    CHECK(ocean.oceanSettings.waveSpeed == 1 && ocean.oceanSettings.waveStrength == .22f);
    restored.grounds.back().update({{"waveSpeed", 0}, {"waveStrength", .4}, {"waveScale", 2},
                                    {"depthColor", true}, {"depthRange", 3}, {"foamEnabled", true},
                                    {"foamWidth", .7}, {"foamSpeed", 0}, {"foamStrength", .3},
                                    {"foamColor", {.8,.9,1}},
                                    {"windAngle", -90}, {"reflectionStrength", .6},
                                    {"sunGlitterStrength", 1.5}, {"shallowColor", {.1,.4,.7}}});
    CHECK(SaveSceneLayout(*sea, restored.Serialize().dump()));
    const auto tuned = LoadSceneDesc(path.string());
    CHECK(tuned && tuned->grounds.size() == 2);
    const auto& settings = tuned->grounds.back().oceanSettings;
    CHECK(settings.shore.depthColor && settings.shore.depthRange == 3);
    CHECK(settings.shore.foamEnabled && settings.shore.foamWidth == .7f);
    CHECK(settings.shore.foamSpeed == 0 && settings.shore.foamStrength == .3f);
    CHECK(settings.shore.foamColor == Vector3(.8f,.9f,1));
    CHECK(settings.waveSpeed == 0 && settings.waveStrength == .4f && settings.waveScale == 2);
    CHECK(std::abs(settings.WindDirection().y + 1.f) < .0001f);
    CHECK(settings.reflectionStrength == .6f && settings.sunGlitterStrength == 1.5f);
    CHECK(settings.shallowColor == Vector3(.1f,.4f,.7f));
    for (const auto* key : {"waveSpeed", "waveStrength", "waveScale", "sunGlitterStrength", "reflectionStrength",
                            "foamWidth", "depthRange", "foamStrength", "foamSpeed"})
    {
        auto invalid = restored.Serialize();
        invalid["ground"][1][key] = -1;
        CHECK(!SaveSceneLayout(*tuned, invalid.dump()));
    }
    CHECK(!SaveSceneLayout(*tuned, R"({"ground":[{"planeSize":1,"ocean":true,"reflectionStrength":2}]})"));
    CHECK(!SaveSceneLayout(*tuned, R"({"ground":[{"planeSize":1,"ocean":true,"waveScale":0}]})"));
    restored.grounds.pop_back();
    CHECK(restored.Serialize().at("ground").at(0).at("tag") == "keep");
    restored.grounds.clear();
    CHECK(!restored.Serialize().contains("ground"));
    CHECK(fs::exists(path.string() + ".bak01"));
    second.Unload();
    fs::remove_all(root);
}
void GroundSelection()
{
    SceneDesc scene;
    scene.sourceJson = R"({"ground":[{"model":"A.glb","tag":"kept"},{"planeSize":20,"ocean":true}]})";
    scene.grounds.resize(2);
    scene.grounds[1].ocean = true;
    LayoutDraft draft(scene);
    CHECK(draft.groundIndex == 0);
    draft.AddGround(draft.grounds[0]);
    CHECK(draft.groundIndex == 2 && draft.groundSources[2] == nullptr);
    draft.grounds[2]["model"] = "B.glb";
    CHECK(draft.grounds[0]["model"] == "A.glb");
    draft.groundIndex = 0;
    draft.RemoveGround();
    CHECK(draft.groundSources[0] == &scene.grounds[1]);
    CHECK(draft.groundSources[1] == nullptr);
    CHECK(draft.Serialize()["ground"][1]["tag"] == "kept");
    draft.AddGround({{"terrain","Studio/Terrain/Hill.terrain.json"}});
    CHECK(draft.groundIndex == 2);
    draft.RemoveGround();
    CHECK(draft.groundIndex == 1);
    draft.RemoveGround();
    draft.RemoveGround();
    CHECK(draft.groundIndex == 0 && draft.groundSources.empty());
    CHECK(!draft.Serialize().contains("ground"));
}

void TerrainPreviewInput()
{
    using terrain_designer::PickTerrain;
    toy::TerrainData grid{20,10,33,std::vector<float>(33*33)};
    auto projection = Matrix4::CreatePerspectiveFOV(Math::ToRadians(55.f),1600,900,.1f,100.f);
    projection.mat[2][0] = -.25f;
    const Vector3 target(-5,0,2.5f);
    for (const auto eye : {Vector3(0,12,-16),Vector3(16,12,0),Vector3(-10,12,14)})
    {
        const auto view = Matrix4::CreateLookAt(eye,Vector3::Zero,Vector3::UnitY);
        const auto screen = Vector3::TransformWithPerspDiv(target,view*projection,1);
        const auto hit = PickTerrain(grid,eye,view,projection,screen.x,screen.y,.1f,100.f);
        CHECK(hit && (*hit-target).Length() < .001f);
        CHECK(!PickTerrain(grid,eye,view,projection,screen.x,screen.y,.1f,2.f));
        CHECK(!PickTerrain(grid,eye,view,projection,1,1,.1f,100.f));
    }

    // A horizontal ray crosses the ridge twice. Select the near slope.
    toy::TerrainData ridge{8,4,3,{0,0,0,4,4,4,0,0,0}};
    const Vector3 eye(0,2,-5);
    const auto hit = PickTerrain(ridge,eye,Matrix4::Identity,projection,-.25f,0,.1f,100.f);
    CHECK(hit && std::abs(hit->z+1) < .001f);

    auto* previous = ImGui::GetCurrentContext();
    auto* context = ImGui::CreateContext();
    ImGui::SetCurrentContext(context);
    TerrainEditor editor;
    editor.Start(grid);
    auto cursor = editor.Cursor(target.x,target.z);
    editor.SculptAt(grid,cursor,true);
    const auto first = grid.heights;
    editor.SculptAt(grid,cursor,false);
    CHECK(grid.heights[8*33+8] > first[8*33+8] && grid.heights[24*33+8] == 0);
    CHECK(editor.UndoStroke(grid));
    CHECK(grid.heights == std::vector<float>(33*33) && !editor.UndoStroke(grid));
    ImGui::GetIO().KeyShift = true;
    editor.SculptAt(grid,cursor,true);
    CHECK(grid.heights[8*33+8] < 0);
    ImGui::DestroyContext(context);
    ImGui::SetCurrentContext(previous);
}

void GeneratedTerrain()
{
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path()/("ToyTerrain_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto dir = root/"Studio/Scenes/Hills";
    fs::create_directories(dir);
    StudioPaths paths(root);
    const std::string logical = "Studio/Terrain/Hill.terrain.json";
    const auto file = paths.Resolve(logical);
    TerrainAsset asset;
    asset.texture = "Studio/Textures/Grass.png";
    asset.color = {.5f,.6f,.7f};
    asset.repeat = {4,6};
    asset.grid = {20,10,33,std::vector<float>(33*33)};
    TerrainMesh brush(asset.grid);
    brush.BeginStroke();
    brush.Brush(TerrainMesh::RaiseLower,0,0,4,1,0);
    brush.Undo();
    CHECK(brush.Heights() == asset.grid.heights);
    brush.Redo();
    asset.grid.heights = brush.Heights();
    CHECK(asset.grid.heights[16*33+16] == 1);
    const auto expanded = asset.grid.Resized(40,30,65);
    CHECK(expanded.heights[32*65+32] == 1 && expanded.width == 40);
    CHECK(expanded.Resized(20,10,33).heights == asset.grid.heights);
    asset.Save(file,false);
    CHECK(TerrainAsset::List(paths) == std::vector<std::string>{logical});
    auto loaded = TerrainAsset::Load(file);
    CHECK(loaded.grid.heights == asset.grid.heights);
    CHECK(loaded.color == asset.color && loaded.repeat == asset.repeat && loaded.texture == asset.texture);
    auto geometry = loaded.Geometry();
    CHECK(geometry->GetNumVerts() == 1089 && geometry->GetPolygons().size() == 2048);
    const auto& face = geometry->GetPolygons().front();
    CHECK(Vector3::Cross(face.b-face.a,face.c-face.a).y < 0);
    auto rejects = [](auto action) {
        try
        {
            action();
        }
        catch (const std::exception&)
        {
            return true;
        }
        return false;
    };
    CHECK(rejects([&] { loaded.Save(file,false); }));
    loaded.grid.heights[16*33+16] = 2;
    loaded.Save(file,true);
    CHECK(rejects([&] { asset.Save(file,true); }));
    const auto copy = paths.Resolve("Studio/Terrain/Other.terrain.json");
    asset.Save(copy,false);
    CHECK(TerrainAsset::Load(copy).grid.heights[16*33+16] == 1);

    // Headless runtime still uses the height field when no texture backend is available.
    std::ofstream(dir/"Layout.json") << R"({"ground":[{"terrain":"Studio/Terrain/Hill.terrain.json",
        "position":[3,4,7],"scale":[2,3,1]}]})";
    struct Hills : IScene { const char* GetSceneID() const override { return "Hills"; } };
    toy::Application app;
    app.GetAssetManager()->Mount(toy::Mount::Assets,root);
    app.GetAssetManager()->Mount(toy::Mount::Studio,root/"Studio");
    Hills scene;
    scene.Init({&app});
    const auto* desc = scene.GetSceneDesc();
    CHECK(desc && desc->grounds.size() == 1 && desc->grounds[0].terrain == logical);
    CHECK(LayoutDraft(*desc).Serialize()["ground"][0]["terrain"] == logical);
    CHECK(std::abs(scene.TerrainPoint(3,7).y-10) < .001f);
    CHECK(scene.GetTerrainArea() && scene.GetTerrainArea()->min == Vector3(-16,0,3));
    CHECK(scene.GetPlayArea() && scene.GetPlayArea()->max == Vector3(22,0,11));
    CHECK(!SaveSceneLayout(*desc,R"({"ground":[{"terrain":"Hill.terrain.json","model":"Hill.glb"}]})"));
    CHECK(!SaveSceneLayout(*desc,R"({"ground":[{"terrain":"../Hill.terrain.json"}]})"));
    scene.Unload();
    CHECK(!app.GetPhysWorld()->Terrain().PolygonCount());
    fs::resize_file(file.parent_path()/"Hill.height",4);
    CHECK(rejects([&] { TerrainAsset::Load(file); }));
    fs::remove_all(root);
}

void TerrainEditing()
{
    namespace fs = std::filesystem;
    const auto repo = fs::path(__FILE__).parent_path().parent_path().parent_path();
    const auto root = fs::temp_directory_path() / ("TerrainEdit_" + std::to_string(SDL_GetTicksNS()));
    for (auto file : {"Game/OniTaiji/Studio/Terrain/FieldIsland.glb",
                      "Game/OniTaiji/Studio/Terrain/Snow.glb", "ToyKit/Assets/Terrain/Field.glb"})
    {
        TerrainMesh mesh(repo / file);
        CHECK(!mesh.EditedCopy());
        const auto i = mesh.vertices.size()/2;
        const auto p = mesh.vertices[i];
        mesh.BeginStroke();
        mesh.Brush(TerrainMesh::RaiseLower,p.x,p.z,10,.5f,0);
        CHECK(mesh.vertices[i].y == p.y + .5f);
        mesh.Brush(TerrainMesh::RaiseLower,p.x,p.z,10,-1,0);
        CHECK(mesh.vertices[i].y < p.y);
        mesh.Undo();
        CHECK(mesh.vertices[i] == p);
        mesh.Brush(TerrainMesh::Flatten,p.x,p.z,1,1,32);
        mesh.Brush(TerrainMesh::Smooth,p.x,p.z,1,.5f,0);
        CHECK(mesh.vertices[i].y < 32);
        mesh.Brush(TerrainMesh::Restore,p.x,p.z,1,1,0);
        CHECK(std::abs(mesh.vertices[i].y-p.y) < .00001f);
        mesh.Brush(TerrainMesh::Flatten,p.x,p.z,1,1,32);
        const auto copy = root / fs::path(file).filename();
        mesh.Save(copy);
        mesh.Reset();
        CHECK(mesh.vertices[i] == p);
        bool rejected = false;
        try
        {
            mesh.Save(copy);
        }
        catch (const fs::filesystem_error&)
        {
            rejected = true;
        }
        CHECK(rejected);
        TerrainMesh edited(copy);
        CHECK(edited.EditedCopy() && edited.vertices[i].y == 32);
        toy::AssetManager assets;
        assets.Mount(toy::Mount::Studio, root);
        const auto name = copy.filename().string();
        const auto runtime = assets.GetMesh(toy::Mount::Studio, name);
        CHECK(runtime);
        auto height = [&](const auto& loaded) {
            toy::TerrainCollision terrain;
            terrain.SetPolygons(loaded->GetVertexArray().front()->GetWorldPolygons(Matrix4::Identity));
            toy::GroundHit hit;
            CHECK(terrain.HighestAt(Vector3(p.x, 0, -p.z), hit));
            return hit.y;
        };
        CHECK(std::abs(height(runtime)-32) < .001f);
        edited.Brush(TerrainMesh::RaiseLower,p.x,p.z,1,-1,0);
        edited.Save(copy,true);
        assets.InvalidateMesh("Studio/" + name);
        const auto updated = assets.GetMesh(toy::Mount::Studio, name);
        CHECK(updated && updated != runtime);
        CHECK(std::abs(height(updated)-31) < .001f);
        CHECK(std::abs(height(runtime)-32) < .001f);
        rejected = false;
        try
        {
            edited.Save(copy,true);
        }
        catch (const std::runtime_error&)
        {
            rejected = true;
        }
        CHECK(rejected);
    }
    fs::remove_all(root);
}
} // namespace

void RunLayoutTests()
{
    {
        LayoutDraft draft(SceneDesc{.sourceJson = "{}"});
        draft.postEffect[0] = {{toy::PostEffectType::CRT, 1}, true, 0, 1, 2, true, true};
        draft.postEffect[1].effect = {toy::PostEffectType::Bloom, .25f};
        auto saved = draft.Serialize();
        std::string error;
        auto loaded = ParseSceneLayout("Layout.json", saved.dump(), error);
        CHECK(loaded && LayoutDraft(*loaded).Serialize() == saved);
        ScenePostEffect effect;
        effect.SetSettings(loaded->postEffect);
        effect.Update(1);
        CHECK(effect.Current().stage0.intensity == .5f);
        CHECK(effect.Current().stage1.intensity == .25f);
        effect.SetPostEffectOverride(toy::PostEffectDesc{});
        effect.Update(1.5f);
        CHECK(effect.Current().stage0.type == toy::PostEffectType::None);
        effect.SetPostEffectOverride(std::nullopt);
        CHECK(effect.Current().stage0.intensity == .75f);
        PostEffectPlayback preview;
        effect.Preview(preview.Sample(draft.postEffect, .5f));
        CHECK(effect.Current().stage0.intensity == .25f);
        effect.Preview(std::nullopt);
        CHECK(effect.Current().stage0.intensity == .75f);
        effect.StopStage(0);
        effect.Update(1);
        CHECK(effect.Current().stage0.intensity == .75f);
        effect.RestartStage(0);
        CHECK(effect.Current().stage0.intensity == 0);
        draft.postEffect[0].loop = false;
        effect.SetSettings(draft.postEffect);
        effect.Update(3);
        CHECK(effect.Current().stage0.intensity == 1);

        auto& post = saved["postEffect"];
        post["stage0"]["animation"]["duration"] = 0;
        CHECK(!ParseSceneLayout("Layout.json", saved.dump(), error));
        post["stage0"]["animation"]["duration"] = 2;
        post["stage0"]["intensity"] = 1;
        CHECK(!ParseSceneLayout("Layout.json", saved.dump(), error));
        post["stage0"].erase("intensity");
        post["stage1"]["intensity"] = 2;
        CHECK(!ParseSceneLayout("Layout.json", saved.dump(), error));
        post.erase("stage1");
        CHECK(!ParseSceneLayout("Layout.json", saved.dump(), error));
    }
    {
        SceneDesc scene{.sourceJson = "{}"};
        LayoutDraft draft(scene);
        CHECK(!draft.background2D.enabled);
        draft.nameBoard = {30, 5};
        auto invalid = draft.Serialize();
        invalid["nameBoard"]["fadeDistance"] = -1;
        std::string boardError;
        CHECK(!ParseSceneLayout("Layout.json", invalid.dump(), boardError));
        std::string error;
        for (auto fit : {BackgroundFit::Cover, BackgroundFit::Contain, BackgroundFit::Stretch})
        {
            draft.background2D = {true, "Studio/Textures/Forest.jpg", fit};
            auto json = draft.Serialize();
            auto loaded = ParseSceneLayout("Layout.json", json.dump(), error);
            CHECK(loaded && loaded->nameBoard.maxDistance == 30 && loaded->nameBoard.fadeDistance == 5);
            CHECK(loaded && loaded->background2D == draft.background2D);
            CHECK(LayoutDraft(*loaded).Serialize() == json);
        }
        draft.background2D.enabled = false;
        auto saved = draft.Serialize();
        auto disabled = ParseSceneLayout("Layout.json", saved.dump(), error);
        CHECK(disabled && disabled->background2D == draft.background2D);
        auto& bg = saved["background2D"];
        bg["enabled"] = true;
        for (auto path : {"", "../outside.jpg", "/outside.jpg", "Studio/Textures/../outside.jpg"})
        {
            bg["texture"] = path;
            CHECK(!ParseSceneLayout("Layout.json", saved.dump(), error));
        }
        bg["texture"] = "bg1.jpg";
        bg["fit"] = "unknown";
        CHECK(!ParseSceneLayout("Layout.json", saved.dump(), error));
        bg.erase("fit");
        CHECK(!ParseSceneLayout("Layout.json", saved.dump(), error));
    }
    {
        LayoutDraft draft(SceneDesc{.sourceJson = "{}"});
        draft.Add(LayoutDraft::Marker, {});
        draft.Current().Move(Vector3(80, 25, 30));
        LayoutOverview camera;
        const PlayArea area{Vector3(-16,0,-9), Vector3(16,0,9)};
        for (float shift : {0.f, .4f, -.4f})
        {
            camera.Fit(draft, area, 1.6f, 1 - std::abs(shift));
            const auto vp = camera.View(1.6f, shift) * camera.Projection(1.6f);
            for (auto p : {area.min, area.max, draft.Current().Position()})
            {
                const auto q = Vector3::TransformWithPerspDiv(p, vp, 1);
                CHECK(std::abs(q.x + shift) < 1 - std::abs(shift));
                CHECK(std::abs(q.y) < 1 && q.z > 0 && q.z < 1);
            }
            for (float zoom : {.5f, 1.f, 4.f})
            {
                camera.zoom = zoom;
                const auto matrix = camera.View(1.6f, shift) * camera.Projection(1.6f);
                const auto start = draft.Current().Position();
                CHECK(camera.DragPosition(start, Vector2::Zero, 500) == start);
                const auto moved = camera.DragPosition(start, Vector2(40, -25), 500);
                CHECK(moved.y == start.y);
                const auto a = Vector3::TransformWithPerspDiv(start, matrix, 1);
                const auto b = Vector3::TransformWithPerspDiv(moved, matrix, 1);
                CHECK(std::abs((b.x - a.x) * 400 - 40) < .001f);
                CHECK(std::abs((a.y - b.y) * 250 + 25) < .001f);
            }
        }
    }
    GroundSelection();
    TerrainPreviewInput();
    GeneratedTerrain();
    TerrainEditing();
    CameraDiagramProjection();
    CaptureAssets();
    CapturePoses();
    SceneCharacterLifecycle();
    LayoutTopSurface();
    DistantTerrain();
    SceneSettingsPaths();
}
} // namespace tests
