#include <chrono>
#include <limits>
#include "Asset/Geometry/Mesh.h"
#include "Asset/Geometry/VertexArray.h"
#include "Asset/Geometry/Polygon.h"
#include "Physics/PhysicsQueries.h"
#include "TestSupport.h"
#include "TestBody.h"
#include "../../Game/ProjectData.h"
#include "KitWorld/Capture/SceneCaptureJson.h"
#include "KitWorld/Capture/SceneCaptureRuntime.h"
#include "KitScene/IScene.h"
#include "KitScene/SceneDefinitionResolver.h"
#include "KitCore/Flow/GameFlow.h"
#include "KitCharacter/CharacterFactory.h"
#include <fstream>
#include <filesystem>
#include "Utils/JsonHelper.h"

namespace tests {
namespace {
using namespace toy::kit;

void CaptureAssets()
{
    namespace fs = std::filesystem;
    auto root = fs::temp_directory_path() / ("CaptureAssets_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(root);
    const auto repo = fs::path(__FILE__).parent_path().parent_path().parent_path();
    for (const auto* folder : {"ToyKit/Assets/Templates/Captures", "Game/OniTaiji/KitGear/Captures"})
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
    const DefinitionPaths local(root, {root, {}});
    auto file = local.Resolve(DefinitionPaths::Capture("Monitor"));
    SceneCaptureDesc d;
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
    d.Validate();
    CHECK(CaptureJson(ParseCapture(CaptureJson(d))) == CaptureJson(d));
    auto rejects = [&](auto change) {
        auto value = d;
        change(value);
        try { value.Validate(); }
        catch (const std::invalid_argument&) { return true; }
        return false;
    };
    CHECK(rejects([](auto& v) { v.id = "../Monitor"; }));
    CHECK(rejects([](auto& v) { v.camera.height = 4097; }));
    CHECK(rejects([](auto& v) { v.attachment.mode = CaptureMount::FollowBone; }));
    CHECK(rejects([](auto& v) { v.mode = toy::CaptureMode::Mirror; }));
    CHECK(rejects([](auto& v) { v.material = static_cast<toy::SurfaceMode>(99); }));
    CHECK(rejects([](auto& v) { v.camera.updateHz = std::numeric_limits<float>::quiet_NaN(); }));
    SaveCapture(local, file, d);
    const DefinitionPaths paths(repo / "Game/OniTaiji", {root, {{DefinitionPaths::Captures, "Presets"}}});
    CHECK(LoadCapture(paths, "Monitor").id == "Monitor");
    SaveCapture(paths, paths.Resolve(DefinitionPaths::Capture(d.id)), d);
    CHECK(CaptureJson(LoadCapture(paths, d.id)) == CaptureJson(d));
    {
        toy::Application app;
        paths.Mount(*app.GetAssetManager());
        SceneLayoutDesc layout;
        layout.capturePresets = {d.id};
        SceneLayoutReferences references;
        SceneDefinitionResolver resolver(paths, "Test");
        CHECK(resolver.LayoutAssets(layout, references, {{d.id, d}}).captures.empty());
        auto resolved = resolver.LayoutAssets(layout, references, {});
        CHECK(resolved.captures.size() == 1);
        fs::remove(paths.Resolve(DefinitionPaths::Capture(d.id)));
        struct Scene : IScene { using IScene::RegisterSceneCapture; } scene;
        scene.RegisterSceneCapture(std::move(resolved.captures.front()));
        CHECK(CaptureJson(scene.CapturePresets().at(d.id)) == CaptureJson(d));
    }
    auto baseline = ReadCapture(file);
    CHECK(CaptureJson(baseline) == CaptureJson(d));
    d.camera.updateHz = 0;
    SaveCapture(local, file, d, &baseline);
    CHECK(ReadCapture(file).camera.updateHz == 0);
    bool conflict = false;
    try
    {
        SaveCapture(local, file, d, &baseline);
    }
    catch (const std::runtime_error&)
    {
        conflict = true;
    }
    CHECK(conflict);
    // 打ち間違えたキーは、黙って無視せず読み込みエラーにする。
    const auto valid = nlohmann::json::parse(CaptureJson(d));
    for (const char* section : {"", "capture", "surface", "attachment"})
    {
        auto json = valid;
        (*section ? json.at(section) : json)["typo"] = 1;
        std::ofstream(file) << json;
        bool unknown = false;
        try { ReadCapture(file); } catch (const std::invalid_argument&) { unknown = true; }
        CHECK(unknown);
    }
    std::ofstream(file) << valid;
    auto badTint = d;
    badTint.tint.y = 1.5f;
    bool rejected = false;
    try
    {
        SaveCapture(local, file, badTint, &d);
    }
    catch (const std::invalid_argument&)
    {
        rejected = true;
    }
    CHECK(rejected && ReadCapture(file).tint == d.tint);
    const auto beforeInvalid = d;
    d.camera.width = 0;
    bool invalid = false;
    try
    {
        SaveCapture(local, file, d, &beforeInvalid);
    }
    catch (const std::invalid_argument&)
    {
        invalid = true;
    }
    CHECK(invalid && ReadCapture(file).camera.width == 320);
    for (const auto* key : {"tint", "scanlineStrength", "bone", "followPosition", "followRotation", "followScale", "hideTarget"})
    {
        auto incomplete = nlohmann::json::parse(CaptureJson(baseline));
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
    auto scene = ParseSceneLayoutDocument("Layout.json", layout.dump(), error);
    CHECK(scene && scene->desc.staticObjects.at(1).captureId == "South");
    CHECK(scene->desc.staticObjects.at(0).worldSurface == false && !scene->desc.staticObjects.at(1).worldSurface.has_value());
    layout["staticObjects"][0]["captureTarget"] = "Guide";
    CHECK(!ParseSceneLayoutDocument("Layout.json", layout.dump(), error));
    layout["npcs"] = nlohmann::json::parse(R"([{"type":"Wizard","targetId":"Guide","position":[0,0,0]}])");
    CHECK(ParseSceneLayoutDocument("Layout.json", layout.dump(), error));
    layout["staticObjects"][1]["captureId"] = "North";
    CHECK(!ParseSceneLayoutDocument("Layout.json", layout.dump(), error));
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
    const auto dir = root / "KitGear/Scenes/Town";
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
        Town() : IScene("Town") {}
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
            RegisterCompanion("Ally", [this](const PlacementDesc& item) { allies.push_back(item.position.x); });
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
    game_entry::ProjectData::Mount(*app.GetAssetManager(), root);
    Town scene;
    scene.Init({&app});
    CHECK(scene.guide.Resolve() && scene.guide.Resolve()->GetPosition().x == 3);
    CHECK(scene.allies == std::vector<float>({5}));
    const auto original = scene.guide;
    scene.Tick(0.1f);
    scene.ReloadDefinitions(toy::kit::SceneReloadScope::SpawnAssets);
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

} // namespace

void RunSceneCaptureTests()
{
    CaptureAssets();
    CapturePoses();
    SceneCharacterLifecycle();
}
} // namespace tests
