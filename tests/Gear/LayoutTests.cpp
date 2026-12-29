#include "KitSpawn/SpawnDifficultyJson.h"
#include "KitCore/ProjectDefaultsJson.h"
#include "KitUI/HUD/HudJson.h"
#include <chrono>
#include "../../ToyKitGear/src/GearEditor/Layout/LayoutRotation.h"
#include "KitStudio/TerrainDocument.h"
#include "KitScene/SceneDefinitionResolver.h"
#include "KitTerrain/TerrainRuntime.h"
#include "../../ToyKitGear/src/GearEditor/Layout/TerrainEditor.h"
#include "../../ToyKitGear/Apps/TerrainDesigner/TerrainPick.h"
#include "Asset/Geometry/Mesh.h"
#include "Asset/Geometry/VertexArray.h"
#include "Asset/Geometry/Polygon.h"
#include "Physics/PhysicsQueries.h"
#include "TestSupport.h"
#include "TestBody.h"
#include "../../Game/ProjectData.h"
#include "KitScene/IScene.h"
#include "KitCore/GameFlow.h"
#include "KitCore/ProjectDefaults.h"
#include "../../ToyKitGear/src/GearEditor/Layout/LayoutPreview.h"
#include "../../ToyKitGear/src/GearEditor/Layout/LayoutOverview.h"
#include "KitCharacter/CharacterFactory.h"
#include <fstream>
#include <filesystem>
#include "Utils/JsonHelper.h"

namespace gear = toy::kit::gear;

namespace tests {
namespace {
using namespace toy::kit;

bool SaveJsonDraft(const DefinitionPaths& paths, const SceneLayoutDocument& document, const std::string& json)
{
    try
    {
        return SaveSceneLayout(paths, document, ParseSceneLayout(json));
    }
    catch (const std::exception&)
    {
        return false;
    }
}

void SpawnDifficultyParity()
{
    namespace fs = std::filesystem;
    const auto game = fs::temp_directory_path() / ("SpawnParity_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(game / "KitGear");
    toy::Application app;
    game_entry::ProjectData::Mount(*app.GetAssetManager(), game);
    struct Stage : IScene
    {
        std::optional<SpawnDifficultyDesc> code;
        std::optional<SpawnerDesc> received;
        fs::path removeBeforeSpawn;
        void OnLayoutLoaded() override
        {
            if (!removeBeforeSpawn.empty()) CHECK(fs::remove(removeBeforeSpawn));
        }
        void DefineWorld() override
        {
            if (code) SetSpawnDifficulty(*code);
            SceneLayoutDesc layout;
            SpawnerDesc group;
            group.type = "Scout";
            group.points.resize(4);
            group.points.front().respawnDelaySec = 2;
            layout.spawners.push_back(group);
            SetLayout(std::move(layout));
            RegisterEnemy("Scout", [this](const SpawnerDesc& desc) { received = desc; });
        }
    };
    const auto run = [&](std::optional<SpawnDifficultyDesc> code) {
        Stage scene;
        scene.code = code;
        scene.Init({&app});
        CHECK(scene.received && scene.GetSceneLayoutDesc()->spawners.front().points.size() == 4);
        scene.Unload();
        return *scene.received;
    };
    const auto original = run({});
    CHECK(original.points.size() == 4);
    const SpawnDifficultyDesc easy{.5, 1.5f};
    const auto direct = run(easy);
    CHECK(direct.points.size() == 2 && direct.respawnDelaySec == 15 && direct.points.front().respawnDelaySec == 3);
    SpawnDifficultyDocument settings{"Easy", {{"Easy", easy}}, {}};
    const auto file = game / "KitGear/Difficulty.json";
    SaveSpawnDifficulty(game_entry::ProjectData(game), settings);
    CHECK(run({}) == direct);
    CHECK(run(SpawnDifficultyDesc{}) == original);
    Stage offline;
    offline.removeBeforeSpawn = file;
    offline.Init({&app});
    CHECK(offline.received == direct);
    offline.Unload();
    CHECK(run({}) == original);
    std::ofstream(file) << R"({"active":"Missing"})";
    CHECK(run({}) == original);
    fs::remove_all(game);
}

void LayoutTopSurface()
{
    namespace fs = std::filesystem;
    const auto assets = fs::temp_directory_path() / ("ToyKitTop_" + std::to_string(SDL_GetTicksNS()));
    const game_entry::ProjectData paths(assets);
    const auto dir = assets / "KitGear/Scenes/Top";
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
        const SceneLayoutDesc* fromCode = nullptr;
        std::vector<Vector3> created;
        Scene() : IScene("Top") {}
        using IScene::UseFixedCamera;
        void DefineWorld() override
        {
            if (fromCode) SetLayout(*fromCode);
            auto box = [this](const PlacementDesc& item) {
                created.push_back(item.position);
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
            RegisterNPC("Guide", [](const PlacementDesc&) {});
            RegisterEnemy("Scout", [](const SpawnerDesc& d) { CHECK(d.points.front().onTop == true); });
        }
    };
    toy::Application app;
    game_entry::ProjectData::Mount(*app.GetAssetManager(), assets);
    app.GetPhysWorld()->Terrain().SetPolygons({toy::Polygon{Vector3(0,2,0),Vector3(0,2,10),Vector3(10,2,0)}});
    Scene scene;
    scene.Init({&app});
    // JSON の省略規則は C++ の初期値から独立に検証する。
    SceneLayoutDesc direct;
    direct.nameBoard = {30, 5};
    direct.playArea = PlayArea{Vector3(-16,0,-9), Vector3(16,0,9)};
    direct.markers = {{.id="Eye", .position=Vector3(0,5,1)}, {.id="Target", .position=Vector3(1,2,3)}};
    direct.player = PlacementDesc{.position=Vector3(1,-10,1), .onTop=true};
    direct.staticObjects = {
        {.type="Box", .position=Vector3(1,-30,1), .onTop=true},
        {.type="Box", .position=Vector3(1,4,1)},
        {.type="Wall", .position=Vector3(1,20,1)}
    };
    direct.npcs = {
        {.type="Guide", .position=Vector3(1,12,1)},
        {.type="Guide", .position=Vector3(40,9,40), .onTop=true},
        {.type="Guide", .position=Vector3(4,-3,1), .onTop=true}
    };
    direct.spawners = {{"Scout", 1, {{.position=Vector3(1,0,1), .onTop=true}}}};
    CHECK(scene.Editing().Layout() && scene.Editing().Layout()->desc == direct);
    auto* layout = scene.GetSceneLayoutDesc();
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
    gear::LayoutDraft areaDraft(*scene.Editing().Layout(), layout);
    areaDraft.Add(gear::LayoutDraft::Static, "Object/Pillar");
    const auto firstId = areaDraft.Current().Placement()->targetId;
    CHECK(!firstId.empty());
    areaDraft.Current().Placement()->playSoundOnSpawn = false;
    areaDraft.Current().Move(Vector3(3,4,5));
    areaDraft.Duplicate();
    CHECK(areaDraft.Current().Placement()->type == "Object/Pillar");
    CHECK(!areaDraft.Current().Placement()->playSoundOnSpawn);
    areaDraft.Current().Placement()->playSoundOnSpawn = true;
    areaDraft.Current().Revert();
    CHECK(!areaDraft.Current().Placement()->playSoundOnSpawn);
    CHECK(areaDraft.Current().Placement()->targetId != firstId && !areaDraft.Current().Placement()->targetId.empty());
    CHECK(areaDraft.Current().Position() == Vector3(4,4,5));
    areaDraft.Delete();
    areaDraft.RevertAll(*scene.Editing().Layout());
    CHECK(areaDraft.Current().source == &layout->player->position);
    CHECK(areaDraft.Current().Position().y == -10 && !areaDraft.Current().Changed());
    gear::LayoutPreview preview(scene);
    auto& box = areaDraft.groups.at(4).rows.at(0);
    const auto* target = scene.FindPreviewTarget(*box.source);
    CHECK(target && target->get().position.y == 6);
    box.Placement()->onTop = false;
    box.Move(Vector3(3,9,3));
    preview.Apply(box);
    CHECK(target->get().position.y == 9);
    box.Placement()->scale = -1;
    box.Move(Vector3(3,10,3));
    preview.Apply(box);
    CHECK(target->get().position.y == 9);
    box.Revert();
    preview.Apply(box);
    CHECK(target->get().position.y == 6 && box.Position().y == -30);
    box.Placement()->onTop = false;
    preview.Apply(box);
    CHECK(target->get().position.y == -30);
    preview.RestoreAll();
    CHECK(target->get().position.y == 6);
    box.Revert();
    areaDraft.desc.playArea->min.x = 16;
    CHECK(!areaDraft.Save(paths, *scene.Editing().Layout()));
    areaDraft.desc.playArea.reset();
    CHECK(!areaDraft.desc.playArea);
    CHECK(layout->npcs[0].position.y == 12 && layout->npcs[1].position.y == 9 && layout->npcs[2].position.y == 2);
    auto p = layout->staticObjects[0].position;
    CHECK(scene.SnapToTop(p, &layout->staticObjects[0].position) && p.y == 6);
    auto saved = nlohmann::json::parse(SceneLayoutJson(areaDraft.desc));
    CHECK(saved["player"]["position"][1] == -10 && saved["player"]["onTop"] == true);
    CHECK(saved["staticObjects"][0]["position"][1] == -30);
    const auto resolved = *layout;
    CHECK(scene.created.size() == 3);
    CHECK(areaDraft.Save(paths, *scene.Editing().Layout()));
    scene.Unload();
    CHECK(!stage.GetPlayArea() && !app.GetNameBoardDistance());
    // 編集後のファイルが存在していても C++ は元の範囲と生成結果を使う。
    Scene coded;
    coded.fromCode = &direct;
    coded.Init({&app});
    CHECK(!coded.Editing().Layout() && coded.GetSceneLayoutDesc());
    CHECK(*coded.GetSceneLayoutDesc() == resolved && coded.created == scene.created);
    CHECK(coded.GetPlayArea() == direct.playArea);
    coded.Unload();

    Scene restarted;
    restarted.Init({&app});
    CHECK(restarted.Editing().Layout() && restarted.Editing().Layout()->desc == areaDraft.desc);
    CHECK(restarted.GetSceneLayoutDesc()->player->position.y == 7);
    CHECK(restarted.GetSceneLayoutDesc()->staticObjects[0].position.y == 6);
    CHECK(restarted.created == scene.created && !restarted.GetPlayArea());
    gear::LayoutDraft stale(*restarted.Editing().Layout(), restarted.GetSceneLayoutDesc());
    stale.desc.player->position.x = 9;
    const auto external = SceneLayoutJson(direct);
    std::ofstream(dir / "Layout.json") << external;
    CHECK(!stale.Save(paths, *restarted.Editing().Layout()));
    std::ifstream current(dir / "Layout.json");
    CHECK(std::string(std::istreambuf_iterator<char>(current), {}) == external);
    restarted.Unload();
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

// 有効な Layout.json が存在しても、不正な C++ 定義をファイルで置き換えない。
void CheckLayoutRoutes(toy::Application& app)
{
    struct CodeScene final : IScene
    {
        CodeScene() : IScene("Stage") {}
        SceneLayoutDesc layout;
        bool applied = false;
        void DefineWorld() override { SetLayout(layout); }
        void OnLayoutLoaded() override { applied = true; }
    };
    for (const auto angles : {Vector3(20, 50, -10), Vector3(15, 90, 30), Vector3(20, -90, 50), Vector3(0, 180, 0)})
    {
        const auto q = Quaternion::FromEulerDegrees(angles);
        const auto a = gear::LayoutAngles(q);
        const auto other = Quaternion::FromEulerDegrees(Vector3(a[0], a[1], a[2]));
        CHECK(std::abs(std::abs(q.x*other.x + q.y*other.y + q.z*other.z + q.w*other.w) - 1) < .00001f);
    }
    SceneLayoutDesc spawn;
    auto& group = spawn.spawners.emplace_back();
    group.type = "Scout";
    group.id = "East";
    group.points.resize(2);
    group.points[1].respawnDelaySec = 0;
    const auto groups = nlohmann::json::parse(SceneLayoutJson(spawn));
    CHECK(!groups.at("spawners")[0].contains("respawnDelaySec"));
    const auto decoded = ParseSceneLayout(groups.dump()).spawners.at(0);
    CHECK(decoded.id == "East");
    CHECK(decoded.respawnDelaySec == 10 && !decoded.points[0].respawnDelaySec);
    CHECK(decoded.points[1].respawnDelaySec == 0);
    SceneLayoutDesc placements;
    placements.player.emplace().rotation = Quaternion::FromEulerDegrees(Vector3(20,30,40));
    placements.markers = {{.id="Start", .yaw=90, .group="Path", .route=MarkerRoute{"End",4,30}, .wait=2},
                          {.id="End", .group="Path"}};
    placements.npcs.push_back({.type="Guard", .scale=2, .patrolGroup="Path", .patrolSpeed=3});
    placements.staticObjects.push_back({.type="Capture/Test", .worldSurface=false, .captureId="Screen"});
    placements.staticObjects.push_back({.type="Object/Fire", .playSoundOnSpawn=false});
    placements.staticObjects.push_back({.type="Object/Fire"});
    const auto entries = nlohmann::json::parse(SceneLayoutJson(placements));
    const auto parsed = ParseSceneLayout(entries.dump());
    CHECK(parsed.player->rotation.z == placements.player->rotation.z && !parsed.player->scale);
    CHECK(parsed.markers[0].route->phase == 30 && parsed.markers[0].yaw == 90 && parsed.markers[0].wait == 2);
    CHECK(parsed.markers[1].id == "End" && parsed.npcs[0].patrolSpeed == 3 && parsed.npcs[0].scale == 2);
    CHECK(!parsed.staticObjects[1].playSoundOnSpawn && parsed.staticObjects[2].playSoundOnSpawn);
    CHECK(!entries.at("staticObjects").at(2).contains("playSoundOnSpawn"));
    CHECK(parsed.staticObjects[0].worldSurface == false && parsed.staticObjects[0].captureId == "Screen");
    SceneLayoutDesc stage;
    stage.grounds.push_back({.model="A.glb", .rotation=Quaternion::FromEulerDegrees(Vector3(10,20,30)), .scale=2, .axisScale=Vector3(2,3,4)});
    stage.grounds.push_back({.collision=false, .planeSize=20, .ocean=true});
    stage.grounds.back().oceanSettings.waveStrength = 0;
    CHECK(stage.grounds.back().ResolveCameraFloor());
    stage.grounds.back().cameraFloor = false;
    stage.grounds.push_back({.collision=false, .planeSize=8, .cameraFloor=true});
    stage.playArea = PlayArea{Vector3(-1,0,-2), Vector3(3,0,4)};
    const auto encoded = nlohmann::json::parse(SceneLayoutJson(stage));
    const auto restored = ParseSceneLayout(encoded.dump());
    CHECK(restored.grounds[0].scale == 2 && restored.grounds[0].axisScale == Vector3(2,3,4));
    CHECK(restored.grounds[0].rotation.x == stage.grounds[0].rotation.x);
    CHECK(restored.grounds[1].collision == false && !restored.grounds[1].autoPlayArea);
    CHECK(!restored.grounds[1].planeColor && restored.grounds[1].oceanSettings.waveStrength == 0);
    CHECK(restored.grounds[1].cameraFloor == false && !restored.grounds[1].ResolveCameraFloor());
    CHECK(restored.grounds[2].ResolveCameraFloor() && !restored.grounds[2].ResolveCollision());
    CHECK(!GroundDesc{.planeSize=8}.ResolveCameraFloor());
    CHECK(restored.playArea && restored.playArea->max.z == 4);
    CHECK(ParseSceneLayout(R"({"ground":[{"planeSize":8}]})").grounds.at(0).planeSize == 8);
    auto reject = [&](SceneLayoutDesc layout, const std::string& draft, const std::string& expected) {
        std::string reason;
        CHECK(!ParseSceneLayoutDocument("Layout.json", draft, reason));
        CHECK(reason.find(expected) != std::string::npos);
        std::string directError;
        try
        {
            ParseSceneLayout(draft);
        }
        catch (const std::invalid_argument& e)
        {
            directError = e.what();
        }
        CHECK(directError == reason);
        CodeScene scene;
        scene.layout = std::move(layout);
        scene.Init({&app});
        CHECK(scene.LayoutBlocked() && !scene.applied);
        CHECK(!scene.GetSceneLayoutDesc() && !scene.Editing().Layout());
        const auto issues = scene.CheckScene();
        CHECK(issues.size() == 1 && issues.front().find(reason) != std::string::npos);
        CHECK(scene.CheckScene({.layout = &scene.layout}) == issues);
        scene.Unload();
    };
    reject({.player = PlacementDesc{.targetId="Hero"}},
           R"({"player":{"position":[0,0,0],"targetId":"Hero"}})", "targetId");
    reject({.npcs = {{.type="Guide", .captureId="Screen"}}},
           R"({"npcs":[{"type":"Guide","position":[0,0,0],"captureId":"Screen"}]})", "captureId");
    reject({.npcs = {{.type="Guide", .patrolSpeed=3}}},
           R"({"npcs":[{"type":"Guide","position":[0,0,0],"patrolSpeed":3}]})", "patrolSpeed");
    reject({.companions = {{.type="Ally", .patrolGroup="Path"}}},
           R"({"companions":[{"type":"Ally","position":[0,0,0],"patrolGroup":"Path"}]})", "patrolGroup");
    reject({.npcs = {{.type="Guard", .playSoundOnSpawn=false}}},
           R"({"npcs":[{"type":"Guard","position":[0,0,0],"playSoundOnSpawn":false}]})", "playSoundOnSpawn");
    reject({.staticObjects = {{.type="Box", .worldSurface=false}}},
           R"({"staticObjects":[{"type":"Box","position":[0,0,0],"worldSurface":false}]})", "worldSurface");
    reject({.particles = {{.type="Fire", .captureTarget="Other"}}},
           R"({"particles":[{"type":"Fire","position":[0,0,0],"captureTarget":"Other"}]})", "captureTarget");
    const auto defaults = ParseSceneLayout(R"({"player":{"position":[0,0,0],"patrolSpeed":2,"captureTarget":"Player"}})");
    CHECK(defaults.player == PlacementDesc{});
    reject({.grounds = {{.model="Box.glb", .planeColor=Vector3(1,1,1)}}},
           R"({"ground":[{"model":"Box.glb","color":[1,1,1]}]})", "color");
    reject({.grounds = {{.model="Box.glb", .oceanSettings={.waveSpeed=0}}}},
           R"({"ground":[{"model":"Box.glb","waveSpeed":0}]})", "oceanSettings");
    reject({.grounds = {{.model="Box.glb", .cameraFloor=true}}},
           R"({"ground":[{"model":"Box.glb","cameraFloor":true}]})", "cameraFloor");
    reject({.grounds = {{.scale=2, .planeSize=5}}},
           R"({"ground":[{"planeSize":5,"scale":2}]})", "scale");
    CHECK(ParseSceneLayout(R"({"ground":[{"planeSize":5,"scale":1}]})").grounds.front().scale == 1);
    reject({.grounds = {{.planeSize = 0}}}, R"({"ground":[{"planeSize":0}]})", "planeSize");
    reject({.background2D = {true, "../sky.png"}},
           R"({"background2D":{"enabled":true,"texture":"../sky.png","fit":"Cover"}})", "background2D");
    reject({.markers = {{.id = "Eye", .route = MarkerRoute{"Missing"}}}},
           R"({"markers":[{"id":"Eye","position":[0,0,0],"route":{"to":"Missing"}}]})", "destination");
    reject({.player = PlacementDesc{.scale = 0}}, R"({"player":{"position":[0,0,0],"scale":0}})", "scale");
    reject({.npcs = {{.type = "Guard", .patrolGroup = "Town"}}},
           R"({"npcs":[{"type":"Guard","position":[0,0,0],"patrolGroup":"Town"}]})", "patrol");
    reject({.spawners = {{"Guard", 1, {{.maxAlive = 0}}}}},
           R"({"spawners":[{"type":"Guard","respawnDelaySec":1,"points":[{"position":[0,0,0],"onTop":false,"maxAlive":0}]}]})",
           "maxAlive");

    CodeScene valid;
    valid.layout.markers = {{.id = "Eye", .route = MarkerRoute{"Gate"}}, {.id = "Gate"}};
    valid.Init({&app});
    CHECK(!valid.LayoutBlocked() && valid.applied && !valid.Editing().Layout());
    CHECK(valid.FindMarker("Gate") && valid.CheckScene().empty());
    valid.Unload();
}

// シーン設定から参照するアセットが、プロジェクト内の正しい場所に解決されることを確認する。
void SceneSettingsPaths()
{
    namespace fs = std::filesystem;
    const DefinitionPaths customPaths("Game", {"Data", {{"Scenes", "Maps/Levels"}, {"Terrain", "Maps/Ground"}}});
    using File = DefinitionPaths::SceneFile;
    const auto scene = customPaths.Resolve(DefinitionPaths::Scene("Snow_2"));
    CHECK(scene == "Data/Maps/Levels/Snow_2");
    for (auto kind : {File::Layout, File::Environment, File::Audio, File::Phases, File::HudAssignment})
    {
        CHECK(customPaths.Resolve(DefinitionPaths::ScenePath("Snow_2", kind)) == DefinitionPaths::SceneFileIn(scene, kind));
        CHECK(DefinitionPaths::ScenePath("../Field", kind).empty());
    }
    const auto preset = DefinitionPaths::EnvironmentPreset("Snow_2", "Night");
    CHECK(customPaths.Resolve(preset) == scene / "Environments/Night.json");
    CHECK(customPaths.SceneDestination(preset, File::Environment) == customPaths.Resolve(preset));
    CHECK(customPaths.SceneDestination(preset, File::Audio).empty());
    CHECK(customPaths.SceneDestination(DefinitionPaths::Flow(), File::Environment).empty());
    CHECK(customPaths.SceneDestination(preset.parent_path() / "Night", File::Environment).empty());
    CHECK(customPaths.SceneDestination(preset.parent_path() / "../Night.json", File::Environment).empty());
    CHECK(DefinitionPaths::EnvironmentPresetId("Snow_2", preset) == "Night");
    CHECK(DefinitionPaths::EnvironmentPresetId("Other", preset).empty());
    CHECK(DefinitionPaths::EnvironmentPreset("Snow_2", "../Night").empty());
    CHECK(DefinitionPaths::EnvironmentPresetId("Snow_2", DefinitionPaths::ScenePath("Snow_2", File::Environment)) == "Default");
    CHECK(DefinitionPaths::EnvironmentPresetId("Snow_2", preset.parent_path() / "Default.json").empty());
    const auto terrain = customPaths.Resolve(DefinitionPaths::TerrainFile("Hill"));
    CHECK(DefinitionPaths::TerrainId(terrain) == "Hill");
    CHECK(DefinitionPaths::TerrainHeight(terrain) == "Data/Maps/Ground/Hill.height");
    CHECK(DefinitionPaths::TerrainId("Hill.json").empty());
    CHECK(DefinitionPaths::TerrainId("Hill.bad.terrain.json").empty());
    CHECK(DefinitionPaths::Scene("Snow_2") == "Definitions/Scenes/Snow_2");
    CHECK(DefinitionPaths::Scene("").empty());
    CHECK(DefinitionPaths::Scene("../Field").empty());
    CHECK(DefinitionPaths::Scene("A/B").empty());

    struct Stage final : IScene
    {
        Stage() : IScene("Stage") {}
        int phase = 0;
        void DefineWorld() override
        {
            CHECK(!GetSceneLayoutDesc());
            CHECK(!Markers().Find("Eye") && Markers().Group("Town").empty());
            CHECK(Markers().Routes("Spikes").empty());
            RegisterStaticObject("Tree", [this](const PlacementDesc&) { CHECK(phase++ == 0); });
        }
        mutable int checks = 0;
        void ValidateLayout(const SceneLayoutDesc&, SceneDiagnostics&) const override { ++checks; }
        void OnLayoutLoaded() override
        {
            CHECK(checks == 1);
            CHECK(GetSceneLayoutDesc());
            CHECK(phase == (Editing().Layout()->isNew ? 0 : 1));
            phase = 2;
        }
        void SpawnCharacters() override { CHECK(phase++ == 2); }
        void Restart() { RequestChange(std::make_unique<Stage>()); }
    };
    const auto root = fs::temp_directory_path() / ("ToyKitSceneTest_" + std::to_string(SDL_GetTicksNS()));
    CHECK(fs::create_directory(root));
    toy::Application app;
    const auto old = root / "Assets/Scenes/Stage";
    fs::create_directories(old);
    std::ofstream(old / "Layout.json") << "{}";
    std::ofstream(old / "Audio.json") << R"({"mode":"Stop"})";
    DefinitionPaths(root, {}).Mount(*app.GetAssetManager());
    struct CodeScene final : IScene
    {
        CodeScene() : IScene("Stage") {}
    } code;
    code.Init({&app});
    CHECK(!code.Editing().Layout() && !code.GetSceneLayoutDesc());
    CHECK(code.GetAudio().Settings().mode == BGMMode::Continue);
    code.Unload();
    game_entry::ProjectData::Mount(*app.GetAssetManager(), root);
    const game_entry::ProjectData paths(root);
    const auto path = root / "KitGear" / "Scenes" / "Stage" / "Layout.json";
    SceneLayoutDocument invalidTarget;
    invalidTarget.path = (root / "Other/Stage/Layout.json").string();
    invalidTarget.isNew = true;
    CHECK(!SaveSceneLayout(paths, invalidTarget, {}));
    Stage first;
    first.Init({&app});
    const auto* draft = first.Editing().Layout();
    CHECK(draft && draft->isNew && !fs::exists(path));
    CHECK(first.phase == 3);
    first.ReloadDefinitions(toy::kit::SceneReloadScope::Hud);
    CHECK(first.checks == 1 && !first.LayoutBlocked());
    CHECK(!first.FindMarker("Eye"));
    gear::LayoutDraft numbered(*draft);
    numbered.desc.companions.push_back({.type="Ally", .targetId="Noriko1"});
    numbered.desc.staticObjects.push_back({.type="Tree", .targetId="Noriko3"});
    numbered.Add(gear::LayoutDraft::NPC, "Noriko");
    CHECK(numbered.Current().Placement()->targetId == "Noriko2");
    numbered.Duplicate();
    CHECK(numbered.Current().Placement()->targetId == "Noriko4");
    numbered.Current().Revert();
    CHECK(numbered.desc.npcs.back().targetId == "Noriko4");
    CHECK(numbered.desc.npcs.front().targetId == "Noriko2");

    gear::LayoutDraft identity(*draft);
    identity.Add(gear::LayoutDraft::NPC, "First");
    const auto firstId = identity.Current().editId;
    identity.Duplicate();
    const auto secondId = identity.Current().editId;
    CHECK(firstId != secondId && !identity.Current().source);
    identity.index = 0;
    identity.Delete();
    CHECK(!identity.selected && identity.groups[identity.group].rows.front().editId == secondId);
    identity.Add(gear::LayoutDraft::NPC, "Third");
    CHECK(identity.Current().editId != firstId && identity.Current().editId != secondId);
    auto& remaining = identity.groups[identity.group].rows.front();
    remaining.Move(Vector3(8,2,4));
    CHECK(remaining.Changed() && identity.desc.npcs.front().position == Vector3(8,2,4));
    remaining.Revert();
    CHECK(!remaining.Changed() && identity.desc.npcs.front().position.x == 1);
    identity.RevertAll(*draft);
    CHECK(identity.desc == draft->desc && !identity.selected);
    identity.AddGround({.planeSize=32});
    const auto implicit = identity.desc;
    identity.desc.grounds.front().collision = true;
    CHECK(identity.desc != implicit);
    identity.desc.grounds.front().collision.reset();
    CHECK(identity.desc == implicit);
    identity.RemoveGround();
    CHECK(identity.desc == draft->desc);
    identity.Add(gear::LayoutDraft::Enemy, "Scout");
    identity.DuplicateSpawner();
    CHECK(identity.desc.spawners.size() == 2);
    CHECK(identity.desc.spawners.back().type == "Scout" && !identity.desc.spawners.back().id.empty());
    identity.RevertAll(*draft);
    identity.Add(gear::LayoutDraft::Enemy, "Scout");
    CHECK(!identity.Current().Point().respawnDelaySec);
    identity.Current().Point().respawnDelaySec = 0;
    identity.Duplicate();
    identity.Current().Point().respawnDelaySec.reset();
    const auto spawn = ParseSceneLayout(SceneLayoutJson(identity.desc)).spawners.at(0);
    CHECK(spawn.respawnDelaySec == SpawnerDesc{}.respawnDelaySec);
    CHECK(spawn.points[0].respawnDelaySec == 0 && !spawn.points[1].respawnDelaySec);
    identity.Current().Revert();
    CHECK(identity.Current().Point().respawnDelaySec == 0);
    gear::LayoutDraft markers(*draft);
    CHECK(markers.desc.markers.empty());
    markers.Add(gear::LayoutDraft::Marker, {});
    markers.Current().Move(Vector3(1, 4.5f, -3));
    markers.Current().MarkerData().id = "Eye";
    markers.Current().MarkerData().yaw = 90;
    markers.Duplicate();
    CHECK(markers.Current().MarkerData().id != "Eye");
    markers.Current().MarkerData().id = "Eye";
    CHECK(!markers.Save(paths, *draft));
    markers.Current().MarkerData().id = "  ";
    CHECK(!markers.Save(paths, *draft));
    markers.Delete();
    auto json = nlohmann::json::parse(SceneLayoutJson(markers.desc));
    CHECK(json.at("markers").size() == 1);
    auto& points = json["markers"];
    points[0]["group"] = "Spikes";
    points[0]["route"] = {{"to", "StartPoint"}, {"period", 4.5}, {"phase", 90}};
    CHECK(!SaveJsonDraft(paths, *draft, json.dump())); // missing destination
    SceneLayoutDesc invalidDraft;
    invalidDraft.markers.push_back({.id="Eye", .route=MarkerRoute{"StartPoint"}});
    first.Hud().Bind("Life", HudSlotType::Gauge, {}, [](const auto&, const auto&) {});
    auto hudDraft = ParseHudLayout(R"({"version":1,"id":"Stage","slots":[
        {"id":"Life","type":"Text","layout":{"size":[100,20]}}]})");
    const auto issues = first.CheckScene({.layout=&invalidDraft, .hud=&hudDraft});
    CHECK(issues.size() == 2);
    CHECK(issues[0].find("Layout.json") != std::string::npos && issues[0].find("Eye") != std::string::npos);
    CHECK(issues[1].find("Stage.json [Life] expected Gauge, got Text") != std::string::npos);
    CHECK(first.CheckScene().empty() && !fs::exists(path));
    points.push_back({{"id", "StartPoint"}, {"position", {0,0,0}}});
    auto invalidRoute = json;
    auto& route = invalidRoute["markers"][0]["route"];
    route["to"] = "Eye";
    CHECK(!SaveJsonDraft(paths, *draft, invalidRoute.dump()));
    route["to"] = "StartPoint";
    route["period"] = 0;
    CHECK(!SaveJsonDraft(paths, *draft, invalidRoute.dump()));
    route["period"] = 4;
    route["phase"] = true;
    CHECK(!SaveJsonDraft(paths, *draft, invalidRoute.dump()));
    json["npcs"] = {{{"type", "Guide"}, {"position", {0,0,0}}, {"patrolGroup", "Town"}, {"patrolSpeed", 3}}};
    points.push_back({{"id", "Gate"}, {"group", "Town"}, {"position", {3,0,1}}, {"wait", .5}});
    CHECK(!SaveJsonDraft(paths, *draft, json.dump()));
    points.push_back({{"id", "House"}, {"group", "Town"}, {"position", {1,0,1}}});
    json["player"] = {{"position", {1,2,3}}};
    json["staticObjects"] = {{{"type", "Tree"}, {"position", {0,0,0}}}};
    CHECK(SaveJsonDraft(paths, *draft, json.dump()));
    CHECK(!SaveJsonDraft(paths, *draft, "{}"));
    std::unique_ptr<IScene> next;
    first.SetRequestChange([&](std::unique_ptr<IScene> scene) { next = std::move(scene); });
    first.Restart();
    CHECK(next && next->CanReloadScene());
    auto again = next->CreateSceneReload();
    CHECK(again && again->CanReloadScene());
    CHECK(dynamic_cast<Stage*>(again->CreateSceneReload().get()));
    first.Unload();
    CheckLayoutRoutes(app);

    Stage second;
    second.Init({&app});
    const auto* loaded = second.Editing().Layout();
    CHECK(loaded && !loaded->isNew && loaded->desc.player);
    CHECK(second.GetSceneLayoutDesc() != &loaded->desc);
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
    SceneLayoutDesc edited;
    edited.markers = {*eye, *start};
    edited.markers.front().route->to = "Missing";
    CHECK(edited.Markers().Routes("Spikes").empty());
    edited.markers.front().route->to = "Eye";
    CHECK(!edited.Markers().Destination(edited.markers.front()));
    CHECK(loaded->desc.npcs.size() == 1 && loaded->desc.npcs[0].patrolGroup == "Town" && loaded->desc.npcs[0].patrolSpeed == 3);
    CHECK(second.FindMarker("Gate")->wait == .5f);
    CHECK(!second.FindMarker("Missing"));
    gear::LayoutDraft reloaded(*loaded);
    CHECK(SceneLayoutJson(reloaded.desc) == SceneLayoutJson(ParseSceneLayout(json.dump())));
    const auto patrols = reloaded.PatrolGroups(gear::LayoutDraft::PatrolFilter::Assigned);
    CHECK(patrols.size() == 1 && patrols.at("Town") == std::vector<Vector3>({Vector3(3,0,1), Vector3(1,0,1)}));
    for (auto& group : reloaded.groups)
    {
        if (group.kind != gear::LayoutDraft::Marker)
        {
            continue;
        }
        group.rows.back().Move(Vector3(7,0,1));
        CHECK(reloaded.PatrolGroups().at("Town").back() == Vector3(7,0,1));
        group.rows.back().MarkerData().group = "Spikes";
        CHECK(reloaded.PatrolGroups().contains("Spikes"));
        CHECK(reloaded.PatrolGroups(gear::LayoutDraft::PatrolFilter::Assigned).empty());
    }
    CHECK(second.FindMarker("House")->position == Vector3(1,0,1));
    CHECK(!SaveJsonDraft(paths, *loaded, R"({"markers":[{"id":"A","position":[0,1]}]})"));
    CHECK(!SaveJsonDraft(paths, *loaded, R"({"markers":[{"id":"A","position":[0,1,2],"yaw":true}]})"));
    CHECK(!SaveJsonDraft(paths, *loaded, R"({"ground":{"model":"Terrain/A.glb"}})"));
    CHECK(!SaveJsonDraft(paths, *loaded, R"({"npcs":[{"type":"Guide","position":[0,0,0],"repeat":{"count":2,"offset":[1,0,0]}}]})"));
    CHECK(!SaveJsonDraft(paths, *loaded, R"({"spawners":[{"type":"Scout","points":[{"position":[0,0,0]}]}]})"));
    CHECK(loaded->desc.player->position == Vector3(1, 2, 3) && loaded->desc.player->type.empty());
    CHECK(!SaveJsonDraft(paths, *loaded, R"({"player":{"type":"../Hero","position":[1,2,3]}})"));
    CHECK(!SaveJsonDraft(paths, *loaded, R"({"player":{"type":"","position":[1,2,3]}})"));
    CHECK(loaded->desc.grounds.empty());
    CHECK(!SaveJsonDraft(paths, *loaded, R"({"ground":[{"model":"../bad.glb"}]})"));
    CHECK(!SaveJsonDraft(paths, *loaded, R"({"ground":[{"model":"x.glb","scale":[1,0,1]}]})"));
    CHECK(!SaveJsonDraft(paths, *loaded, R"({"ground":[{"model":"x.glb","playArea":"Unknown"}]})"));
    CHECK(!SaveJsonDraft(paths, *loaded, R"({"ground":[{"planeSize":0}]})"));
    CHECK(!SaveJsonDraft(paths, *loaded, R"({"ground":[{"planeSize":5,"model":"x.glb"}]})"));
    CHECK(!SaveJsonDraft(paths, *loaded, R"({"ground":[{"planeSize":5,"color":[0,1]}]})"));
    std::string keyError;
    CHECK(!ParseSceneLayoutDocument("Layout.json", R"({"ground":[{"model":"Terrain/A.glb","tag":"keep"}]})", keyError));
    CHECK(keyError.find("ground[0]") != std::string::npos && keyError.find("tag") != std::string::npos);
    CHECK(!SaveJsonDraft(paths, *loaded, R"({"ground":[{"model":"Terrain/A.glb","tag":"keep"}]})"));
    CHECK(SaveJsonDraft(paths, *loaded, R"({"ground":[{"model":"Terrain/A.glb"}]})"));
    const auto single = LoadSceneLayout(path.string());
    CHECK(single && single->desc.grounds.size() == 1);
    const auto& ground = single->desc.grounds.front();
    CHECK(!ground.collision.has_value() && !ground.autoPlayArea.has_value());
    CHECK(ground.ResolveCollision() && !ground.ResolveAutoPlayArea() && ground.axisScale == Vector3(1, 1, 1));
    gear::LayoutDraft edit(*single);
    edit.desc.background2D = {true, "Definitions/Textures/Sky.png", BackgroundFit::Contain};
    edit.AddGround({.model="Terrain/B.glb", .position=Vector3(1,2,3),
                    .rotation=Quaternion(0,.70710678f,0,.70710678f), .scale=1.5f,
                    .axisScale=Vector3(2,3,4), .collision=false, .autoPlayArea=false});
    CHECK(edit.Save(paths, *single));
    const auto multiple = LoadSceneLayout(path.string());
    CHECK(multiple && multiple->desc.grounds.size() == 2);
    CHECK(multiple->desc.background2D == edit.desc.background2D);
    const auto& extra = multiple->desc.grounds.back();
    CHECK(extra.collision == false && extra.autoPlayArea == false);
    CHECK(extra.scale == 1.5f && extra.position == Vector3(1, 2, 3) && extra.axisScale == Vector3(2, 3, 4));
    CHECK(std::abs(extra.rotation.y - 0.707107f) < 0.0001f);
    gear::LayoutDraft restored(*multiple);
    restored.groundIndex = 1;
    restored.RemoveGround();
    restored.AddGround({.position=Vector3(2,-3,4), .autoPlayArea=false, .planeSize=80,
                        .planeColor=Vector3(.25f,.5f,1)});
    CHECK(restored.Save(paths, *multiple));
    const auto mixed = LoadSceneLayout(path.string());
    CHECK(mixed && mixed->desc.grounds.size() == 2 && !mixed->desc.grounds.front().planeSize);
    const auto& plane = mixed->desc.grounds.back();
    CHECK(plane.planeSize == 80 && plane.position == Vector3(2,-3,4));
    CHECK(plane.planeColor == Vector3(.25f,.5f,1) && plane.ResolveCollision() && !plane.ResolveAutoPlayArea());
    restored.desc.grounds.back() = {.planeSize=2000, .ocean=true};
    CHECK(restored.Save(paths, *mixed));
    const auto sea = LoadSceneLayout(path.string());
    CHECK(sea && sea->desc.grounds.size() == 2);
    const auto& ocean = sea->desc.grounds.back();
    const GroundDesc codeOcean{.planeSize = 2000.f, .ocean = true};
    for (const auto* desc : {&codeOcean, &ocean})
    {
        CHECK(desc->ocean && !desc->collision.has_value() && !desc->autoPlayArea.has_value());
        CHECK(!desc->planeColor && desc->ResolvePlaneColor() == Vector3(.015f, .12f, .26f));
        CHECK(!desc->ResolveCollision() && !desc->ResolveAutoPlayArea());
    }
    std::string groundError;
    const auto planes = ParseSceneLayoutDocument("Layout.json", R"({"ground":[
        {"planeSize":10},
        {"planeSize":10,"ocean":true,"collision":true,"playArea":"Auto","color":[1,1,1]}
    ]})", groundError);
    CHECK(planes && planes->desc.grounds.size() == 2);
    CHECK(!planes->desc.grounds[0].ResolveAutoPlayArea());
    CHECK(planes->desc.grounds[1].ResolveAutoPlayArea());
    for (const auto& entry : planes->desc.grounds)
    {
        CHECK(entry.ResolveCollision() && entry.ResolvePlaneColor() == Vector3(1, 1, 1));
    }
    CHECK(!SaveJsonDraft(paths, *sea, R"({"ground":[{"model":"x.glb","ocean":true}]})"));
    CHECK(!ocean.oceanSettings.shore.depthColor && !ocean.oceanSettings.shore.foamEnabled);
    CHECK(ocean.oceanSettings.waveSpeed == 1 && ocean.oceanSettings.waveStrength == .22f);
    auto& seaDraft = restored.desc.grounds.back().oceanSettings;
    seaDraft.waveSpeed = 0;
    seaDraft.waveStrength = .4f;
    seaDraft.waveScale = 2;
    seaDraft.windAngle = -90;
    seaDraft.reflectionStrength = .6f;
    seaDraft.sunGlitterStrength = 1.5f;
    seaDraft.shallowColor = Vector3(.1f,.4f,.7f);
    seaDraft.shore.depthColor = seaDraft.shore.foamEnabled = true;
    seaDraft.shore.depthRange = 3;
    seaDraft.shore.foamWidth = .7f;
    seaDraft.shore.foamSpeed = 0;
    seaDraft.shore.foamStrength = .3f;
    seaDraft.shore.foamColor = Vector3(.8f,.9f,1);
    CHECK(restored.Save(paths, *sea));
    const auto tuned = LoadSceneLayout(path.string());
    CHECK(tuned && tuned->desc.grounds.size() == 2);
    const auto& settings = tuned->desc.grounds.back().oceanSettings;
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
        auto invalid = nlohmann::json::parse(SceneLayoutJson(restored.desc));
        invalid["ground"][1][key] = -1;
        CHECK(!SaveJsonDraft(paths, *tuned, invalid.dump()));
    }
    CHECK(!SaveJsonDraft(paths, *tuned, R"({"ground":[{"planeSize":1,"ocean":true,"reflectionStrength":2}]})"));
    CHECK(!SaveJsonDraft(paths, *tuned, R"({"ground":[{"planeSize":1,"ocean":true,"waveScale":0}]})"));
    // 海の既定値と同じ値を明示した場合も、保存後に通常平面に戻すと違いが出る。
    gear::LayoutDraft draftSea(*tuned);
    draftSea.AddGround({.collision=false, .autoPlayArea=false, .planeSize=20,
                        .ocean=true, .planeColor=Vector3(.015f,.12f,.26f)});
    CHECK(draftSea.Save(paths, *tuned));
    const auto reopened = LoadSceneLayout(path.string());
    CHECK(reopened && reopened->desc.grounds.size() == 3);
    gear::LayoutDraft asPlanes(*reopened);
    for (auto index : {1, 2})
    {
        asPlanes.desc.grounds[index].ocean = false;
    }
    CHECK(asPlanes.Save(paths, *reopened));
    const auto changed = LoadSceneLayout(path.string());
    CHECK(changed && changed->desc.grounds.size() == 3);
    const auto& inherited = changed->desc.grounds[1];
    const auto& fixed = changed->desc.grounds[2];
    CHECK(!inherited.collision.has_value() && !inherited.autoPlayArea.has_value() && !inherited.planeColor);
    CHECK(inherited.ResolveCollision() && !inherited.ResolveAutoPlayArea());
    CHECK(inherited.ResolvePlaneColor() == Vector3(1, 1, 1));
    CHECK(fixed.collision == false && fixed.autoPlayArea == false);
    CHECK(!fixed.ResolveCollision() && !fixed.ResolveAutoPlayArea());
    CHECK(fixed.ResolvePlaneColor() == codeOcean.ResolvePlaneColor());
    restored.RemoveGround();
    CHECK(restored.desc.grounds.front().model == "Terrain/A.glb");
    restored.RemoveGround();
    CHECK(restored.desc.grounds.empty());
    CHECK(fs::exists(path.string() + ".bak01"));
    second.Unload();
    fs::remove_all(root);
}
void GroundSelection()
{
    // 既定値と同じ明示値も、再読込後の種類切替では固定される。
    for (bool ocean : {false, true})
    {
        for (auto flag : {std::optional<bool>{}, std::optional{false}, std::optional{true}})
        {
            SceneLayoutDocument original;
            gear::LayoutDraft edit(original);
            edit.AddGround({.collision=flag, .autoPlayArea=flag, .planeSize=10, .ocean=ocean, .cameraFloor=flag});
            auto saved = ParseSceneLayout(SceneLayoutJson(edit.desc));
            CHECK(saved == edit.desc);
            ProjectDefaults defaults;
            defaults.layout = saved;
            auto restored = ParseProjectDefaults(ProjectDefaultsJson(defaults));
            CHECK(restored.layout == saved);
            auto& plane = restored.layout.grounds.front();
            for (bool mode : {ocean, !ocean})
            {
                plane.ocean = mode;
                CHECK(plane.ResolveCollision() == flag.value_or(!mode));
                CHECK(plane.ResolveAutoPlayArea() == flag.value_or(false));
                CHECK(plane.ResolveCameraFloor() == flag.value_or(mode));
                CHECK(ParseSceneLayout(SceneLayoutJson(restored.layout)) == restored.layout);
            }
        }
    }

    SceneLayoutDocument scene;
    scene.desc.grounds = {{.model="A.glb"}, {.planeSize=20, .ocean=true}};
    gear::LayoutDraft draft(scene);
    CHECK(draft.groundIndex == 0);
    draft.AddGround(draft.desc.grounds[0]);
    CHECK(draft.groundIndex == 2 && draft.groundSources[2] == nullptr);
    draft.desc.grounds[2].model = "B.glb";
    CHECK(draft.desc.grounds[0].model == "A.glb");
    draft.groundIndex = 0;
    draft.RemoveGround();
    CHECK(draft.groundSources[0] == &scene.desc.grounds[1]);
    CHECK(draft.groundSources[1] == nullptr);
    CHECK(draft.desc.grounds[1].model == "B.glb");
    draft.AddGround({.terrain="Definitions/Terrain/Hill.terrain.json"});
    CHECK(draft.groundIndex == 2);
    draft.RemoveGround();
    CHECK(draft.groundIndex == 1);
    draft.RemoveGround();
    draft.RemoveGround();
    CHECK(draft.groundIndex == 0 && draft.groundSources.empty());
    CHECK(draft.desc.grounds.empty());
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
    gear::TerrainEditor editor;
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
    const auto dir = root/"KitGear/Scenes/Hills";
    fs::create_directories(dir);
    game_entry::ProjectData paths(root);
    const auto logical = DefinitionPaths::TerrainFile("Hill").generic_string();
    const auto file = paths.Resolve(logical);
    TerrainDocument first;
    auto& asset = first.desc;
    asset.texture = "Definitions/Textures/Grass.png";
    asset.color = {.5f,.6f,.7f};
    asset.repeat = {4,6};
    asset.grid = {20,10,33,std::vector<float>(33*33)};
    toy::kit::TerrainMesh brush(asset.grid);
    brush.BeginStroke();
    brush.Brush(toy::kit::TerrainMesh::RaiseLower,0,0,4,1,0);
    brush.Undo();
    CHECK(brush.Heights() == asset.grid.heights);
    brush.Redo();
    asset.grid.heights = brush.Heights();
    CHECK(asset.grid.heights[16*33+16] == 1);
    const auto expanded = asset.grid.Resized(40,30,65);
    CHECK(expanded.heights[32*65+32] == 1 && expanded.width == 40);
    CHECK(expanded.Resized(20,10,33).heights == asset.grid.heights);
    first.SaveAs(paths, file);
    CHECK(ListTerrains(paths) == std::vector<std::string>{logical});
    auto second = TerrainDocument::Open(paths, file);
    auto& loaded = second.desc;
    CHECK(loaded.grid.heights == asset.grid.heights);
    CHECK(loaded.color == asset.color && loaded.repeat == asset.repeat && loaded.texture == asset.texture);
    auto geometry = TerrainGeometry(loaded);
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
    CHECK(rejects([&] { second.SaveAs(paths, file); }));
    CHECK(rejects([&] { second.SaveAs(paths, dir / "Outside.terrain.json"); }));
    const auto linked = file.parent_path() / "Linked.terrain.json";
    std::error_code linkError;
    fs::create_symlink(root / "missing", DefinitionPaths::TerrainHeight(linked), linkError);
    if (!linkError)
    {
        CHECK(rejects([&] { second.SaveAs(paths, linked); }));
        CHECK(!fs::exists(linked) && !fs::exists(root / "missing"));
        fs::remove(DefinitionPaths::TerrainHeight(linked));
        const auto stored = DefinitionPaths::TerrainHeight(file);
        fs::rename(stored, root / "outside.height");
        fs::create_symlink(root / "outside.height", stored);
        CHECK(rejects([&] { ReadTerrain(paths, file); }));
        fs::remove(stored);
        fs::rename(root / "outside.height", stored);
    }
    loaded.grid.heights[16*33+16] = 2;
    CHECK(loaded != asset);
    std::ofstream(file.string() + ".tmp") << "busy";
    CHECK(rejects([&] { second.Save(paths, file); }));
    CHECK(ReadTerrain(paths, file) == asset);
    fs::remove(file.string() + ".tmp");
    second.Save(paths, file);
    CHECK(fs::exists(file.string() + ".bak01"));
    CHECK(fs::exists(file.parent_path() / "Hill.height.bak01"));
    CHECK(ReadTerrain(paths, file) == loaded);
    CHECK(rejects([&] { first.Save(paths, file); }));
    const auto copy = paths.Resolve(DefinitionPaths::TerrainFile("Other"));
    first.SaveAs(paths, copy);
    CHECK(ReadTerrain(paths, copy).grid.heights[16*33+16] == 1);

    // Headless runtime still uses the height field when no texture backend is available.
    std::ofstream(dir/"Layout.json") << R"({"ground":[{"terrain":"Definitions/Terrain/Hill.terrain.json","playArea":"Auto",
        "position":[3,4,7],"axisScale":[2,3,1]}]})";
    struct Hills : IScene { Hills() : IScene("Hills") {} };
    toy::Application app;
    game_entry::ProjectData::Mount(*app.GetAssetManager(), root);
    Hills scene;
    scene.Init({&app});
    const auto* desc = scene.GetSceneLayoutDesc();
    CHECK(desc && desc->grounds.size() == 1 && desc->grounds[0].terrain == logical);
    auto draft = *desc;
    draft.grounds.front().terrain = DefinitionPaths::TerrainFile("Other").generic_string();
    scene.PrepareDraftTerrains(draft);
    const auto liveIssues = scene.CheckScene();
    const auto draftIssues = scene.CheckScene({.layout=&draft});
    CHECK(std::ranges::any_of(draftIssues, [](const auto& issue) {
        return issue.find("Grass.png") != std::string::npos;
    }));
    fs::rename(file, file.string() + ".saved");
    fs::rename(copy, copy.string() + ".saved");
    scene.PrepareDraftTerrains(draft);
    CHECK(scene.CheckScene() == liveIssues);
    CHECK(scene.CheckScene({.layout=&draft}) == draftIssues);
    fs::rename(file.string() + ".saved", file);
    fs::rename(copy.string() + ".saved", copy);
    const auto* document = scene.Editing().Layout();
    CHECK(document && &document->desc != desc);
    CHECK(gear::LayoutDraft(*document).desc.grounds[0].terrain == logical);
    CHECK(std::abs(scene.TerrainPoint(3,7).y-10) < .001f);
    CHECK(scene.GetTerrainArea() && scene.GetTerrainArea()->min == Vector3(-16,0,3));
    CHECK(scene.GetPlayArea() && scene.GetPlayArea()->max == Vector3(22,0,11));
    CHECK(!SaveJsonDraft(paths, *document, R"({"ground":[{"terrain":"Hill.terrain.json","model":"Hill.glb"}]})"));
    for (auto path : {"Hill.terrain.json", "Assets/Hill.terrain.json", "Definitions/Models/Hill.terrain.json",
                      "Definitions/Terrain/Nested/Hill.terrain.json", "../Hill.terrain.json"})
        CHECK(!SaveJsonDraft(paths, *document, std::string(R"({"ground":[{"terrain":")") + path + R"("}]})"));
    scene.Unload();
    CHECK(!app.GetPhysWorld()->Terrain().PolygonCount());
    // JSON と高さを外した後も、解決済みの地形だけで衝突面を再構築できる。
    SceneLayoutReferences references;
    SceneLayoutDesc layout;
    layout.grounds = {draft.grounds.front(), draft.grounds.front()};
    for (auto& item : layout.grounds) item.terrain = logical;
    const auto resolved = SceneDefinitionResolver(paths, "Hills").LayoutAssets(layout, references, {});
    CHECK(resolved.terrains.size() == 1 && references.terrains.size() == 1);
    const auto height = file.parent_path()/"Hill.height";
    fs::rename(file, dir/"Hill.terrain.json");
    fs::rename(height, dir/"Hill.height");
    Hills offline;
    GroundDesc ground;
    ground.terrain = logical;
    ground.position = Vector3(3,4,7);
    ground.axisScale = Vector3(2,3,1);
    fs::remove(dir/"Layout.json");
    offline.Init({&app});
    offline.GetStage().PlaceGround(ground, resolved.terrains);
    CHECK(rejects([&] { offline.GetStage().PlaceGround(ground, {}); }));
    CHECK(std::abs(offline.TerrainPoint(3,7).y-10) < .001f);
    offline.Unload();
    fs::rename(dir/"Hill.terrain.json", file);
    fs::rename(dir/"Hill.height", height);
    fs::resize_file(height,4);
    CHECK(rejects([&] { second.Save(paths, file); }));
    CHECK(fs::file_size(height) == 4);
    CHECK(rejects([&] { ReadTerrain(paths, file); }));
    fs::remove_all(root);
}

void TerrainEditing()
{
    namespace fs = std::filesystem;
    const auto repo = fs::path(__FILE__).parent_path().parent_path().parent_path();
    const auto root = fs::temp_directory_path() / ("TerrainEdit_" + std::to_string(SDL_GetTicksNS()));
    for (auto file : {"Game/OniTaiji/KitGear/Terrain/Snow.glb", "ToyKit/Assets/Terrain/Field.glb"})
    {
        toy::kit::TerrainMesh mesh(repo / file);
        CHECK(!mesh.EditedCopy());
        const auto i = mesh.vertices.size()/2;
        const auto p = mesh.vertices[i];
        mesh.BeginStroke();
        mesh.Brush(toy::kit::TerrainMesh::RaiseLower,p.x,p.z,10,.5f,0);
        CHECK(std::abs(mesh.vertices[i].y - (p.y + .5f)) < .000001f);
        mesh.Brush(toy::kit::TerrainMesh::RaiseLower,p.x,p.z,10,-1,0);
        CHECK(mesh.vertices[i].y < p.y);
        mesh.Undo();
        CHECK(mesh.vertices[i] == p);
        mesh.Brush(toy::kit::TerrainMesh::Flatten,p.x,p.z,1,1,32);
        mesh.Brush(toy::kit::TerrainMesh::Smooth,p.x,p.z,1,.5f,0);
        CHECK(mesh.vertices[i].y < 32);
        mesh.Brush(toy::kit::TerrainMesh::Restore,p.x,p.z,1,1,0);
        CHECK(std::abs(mesh.vertices[i].y-p.y) < .00001f);
        mesh.Brush(toy::kit::TerrainMesh::Flatten,p.x,p.z,1,1,32);
        const toy::kit::DefinitionPaths paths(root, {root, {}});
        const auto copy = root / "Terrain" / fs::path(file).filename();
        mesh.Save(paths, copy);
        mesh.Reset();
        CHECK(mesh.vertices[i] == p);
        bool rejected = false;
        try
        {
            mesh.Save(paths, copy);
        }
        catch (const fs::filesystem_error&)
        {
            rejected = true;
        }
        CHECK(rejected);
        toy::kit::TerrainMesh edited(copy);
        CHECK(edited.EditedCopy() && edited.vertices[i].y == 32);
        toy::AssetManager assets;
        assets.Mount(toy::Mount::Definitions, copy.parent_path());
        const auto name = copy.filename().string();
        const auto runtime = assets.GetMesh(toy::Mount::Definitions, name);
        CHECK(runtime);
        auto height = [&](const auto& loaded) {
            toy::TerrainCollision terrain;
            terrain.SetPolygons(loaded->GetVertexArray().front()->GetWorldPolygons(Matrix4::Identity));
            toy::GroundHit hit;
            CHECK(terrain.HighestAt(Vector3(p.x, 0, -p.z), hit));
            return hit.y;
        };
        CHECK(std::abs(height(runtime)-32) < .001f);
        edited.Brush(toy::kit::TerrainMesh::RaiseLower,p.x,p.z,1,-1,0);
        edited.Save(paths, copy, true);
        assets.InvalidateMesh("Definitions/" + name);
        const auto updated = assets.GetMesh(toy::Mount::Definitions, name);
        CHECK(updated && updated != runtime);
        CHECK(std::abs(height(updated)-31) < .001f);
        CHECK(std::abs(height(runtime)-32) < .001f);
        rejected = false;
        try
        {
            edited.Save(paths, copy, true);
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
        const SceneLayoutDocument empty;
        gear::LayoutDraft draft(empty);
        draft.desc.postEffect[0] = {{toy::PostEffectType::CRT, 1}, true, 0, 1, 2, true, true};
        draft.desc.postEffect[1].effect = {toy::PostEffectType::Bloom, .25f};
        auto saved = nlohmann::json::parse(SceneLayoutJson(draft.desc));
        std::string error;
        auto loaded = ParseSceneLayoutDocument("Layout.json", saved.dump(), error);
        CHECK(loaded && nlohmann::json::parse(SceneLayoutJson(gear::LayoutDraft(*loaded).desc)) == saved);
        ScenePostEffect effect;
        effect.SetSettings(loaded->desc.postEffect);
        effect.Update(1);
        CHECK(effect.Current().stage0.intensity == .5f);
        CHECK(effect.Current().stage1.intensity == .25f);
        effect.SetPostEffectOverride(toy::PostEffectDesc{});
        effect.Update(1.5f);
        CHECK(effect.Current().stage0.type == toy::PostEffectType::None);
        effect.SetPostEffectOverride(std::nullopt);
        CHECK(effect.Current().stage0.intensity == .75f);
        PostEffectPlayback preview;
        effect.Preview(preview.Sample(draft.desc.postEffect, .5f));
        CHECK(effect.Current().stage0.intensity == .25f);
        effect.Preview(std::nullopt);
        CHECK(effect.Current().stage0.intensity == .75f);
        effect.StopStage(0);
        effect.Update(1);
        CHECK(effect.Current().stage0.intensity == .75f);
        effect.RestartStage(0);
        CHECK(effect.Current().stage0.intensity == 0);
        draft.desc.postEffect[0].loop = false;
        effect.SetSettings(draft.desc.postEffect);
        effect.Update(3);
        CHECK(effect.Current().stage0.intensity == 1);

        auto& post = saved["postEffect"];
        post["stage0"]["animation"]["duration"] = 0;
        CHECK(!ParseSceneLayoutDocument("Layout.json", saved.dump(), error));
        post["stage0"]["animation"]["duration"] = 2;
        post["stage0"]["intensity"] = 1;
        CHECK(!ParseSceneLayoutDocument("Layout.json", saved.dump(), error));
        post["stage0"].erase("intensity");
        post["stage1"]["intensity"] = 2;
        CHECK(!ParseSceneLayoutDocument("Layout.json", saved.dump(), error));
        post.erase("stage1");
        CHECK(!ParseSceneLayoutDocument("Layout.json", saved.dump(), error));
    }
    {
        SceneLayoutDocument scene;
        gear::LayoutDraft draft(scene);
        CHECK(!draft.desc.background2D.enabled);
        draft.desc.nameBoard = {30, 5};
        auto invalid = nlohmann::json::parse(SceneLayoutJson(draft.desc));
        invalid["nameBoard"]["fadeDistance"] = -1;
        std::string boardError;
        CHECK(!ParseSceneLayoutDocument("Layout.json", invalid.dump(), boardError));
        std::string error;
        for (auto fit : {BackgroundFit::Cover, BackgroundFit::Contain, BackgroundFit::Stretch})
        {
            draft.desc.background2D = {true, "Definitions/Textures/Forest.jpg", fit};
            auto json = nlohmann::json::parse(SceneLayoutJson(draft.desc));
            auto loaded = ParseSceneLayoutDocument("Layout.json", json.dump(), error);
            CHECK(loaded && loaded->desc.nameBoard.maxDistance == 30 && loaded->desc.nameBoard.fadeDistance == 5);
            CHECK(loaded && loaded->desc.background2D == draft.desc.background2D);
            CHECK(nlohmann::json::parse(SceneLayoutJson(gear::LayoutDraft(*loaded).desc)) == json);
        }
        draft.desc.background2D.enabled = false;
        auto saved = nlohmann::json::parse(SceneLayoutJson(draft.desc));
        auto disabled = ParseSceneLayoutDocument("Layout.json", saved.dump(), error);
        CHECK(disabled && disabled->desc.background2D == draft.desc.background2D);
        auto& bg = saved["background2D"];
        bg["enabled"] = true;
        for (auto path : {"", "../outside.jpg", "/outside.jpg", "Definitions/Textures/../outside.jpg"})
        {
            bg["texture"] = path;
            CHECK(!ParseSceneLayoutDocument("Layout.json", saved.dump(), error));
        }
        bg["texture"] = "bg1.jpg";
        bg["fit"] = "unknown";
        CHECK(!ParseSceneLayoutDocument("Layout.json", saved.dump(), error));
        bg.erase("fit");
        CHECK(!ParseSceneLayoutDocument("Layout.json", saved.dump(), error));
    }
    {
        const SceneLayoutDocument empty;
        gear::LayoutDraft draft(empty);
        draft.Add(gear::LayoutDraft::Marker, {});
        draft.Current().Move(Vector3(80, 25, 30));
        gear::LayoutOverview camera;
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
    SpawnDifficultyParity();
    LayoutTopSurface();
    DistantTerrain();
    SceneSettingsPaths();
}
} // namespace tests
