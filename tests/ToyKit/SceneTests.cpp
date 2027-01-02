#include "KitScenario/Cutscene/ShotSequence.h"
#include "KitGameplay/Quest/Quest.h"
#include "KitCore/Save/SaveSlot.h"
#include "KitUI/Menu/PartyMenu.h"
#include "KitGameplay/Encounter/EnemyWave.h"
#include "KitGameplay/Encounter/BossEncounter.h"
#include "KitGameplay/Party/PartyRoster.h"
#include "KitGameplay/Party/PartyDeployment.h"
#include "KitScenario/Cutscene/Cutscene.h"
#include "KitGameplay/Item/ItemDocument.h"
#include "KitUI/Menu/MenuDocument.h"
#include "KitGameplay/Item/Inventory.h"
#include "KitGameplay/Item/ItemJson.h"
#include "KitCore/Flow/FlowJson.h"
#include "KitEvent/EventDocument.h"
#include "KitCore/Project/ProjectDefaultsJson.h"
#include "KitWorld/Effect/EffectActorJson.h"
#include "KitWorld/Light/LocalLightJson.h"
#include "KitWorld/Object/ObjectJson.h"
#include "../../Game/ProjectData.h"
#include "TestSupport.h"
#include "TestBody.h"
#include "KitGameplay/Cooldown.h"
#include "KitScenario/Dialogue/DialogueShot.h"
#include "KitScenario/Cutscene/CutsceneView.h"
#include "Camera/FixedCameraComponent.h"
#include "KitScenario/Dialogue/DialogueController.h"
#include "ToyLib.h"
#include "Render/VK/VKRenderer.h"
#include "Physics/BoundingVolumeComponent.h"
#include <cmath>
#include <type_traits>
#include <limits>
#include <fstream>
#include "Input/Shortcuts.h"
#include "KitCore/Application/GameApplication.h"
#include "KitWorld/Object/ObjectDesc.h"
#include "json.hpp"
#include "KitScene/IScene.h"
#include "KitScene/SceneDefinitionResolver.h"
#include <optional>
#include "KitWorld/Effect/EffectActor.h"

namespace tests {
namespace {
using namespace toy::kit;

void PrimitiveObjects()
{
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / ("PrimitiveObjects_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(dir);
    ItemDocument items(DefinitionPaths(dir, {dir, {}}));
    items.Save({.id="Peach", .name="桃"});
    items.Open("Peach");
    CHECK(!items.ChangedOnDisk());
    auto peach = items.Baseline();
    peach.maxStack = 999;
    peach.use = ItemUseDesc{false, {{GameplayEffectType::HealHP, 30}, {GameplayEffectType::HealMP, 5}}};
    const auto path = items.Destination("Peach");
    std::ofstream(path.string() + ".tmp") << "busy";
    try { items.Save(peach); CHECK(false); } catch (const std::runtime_error&) {}
    CHECK(!items.ChangedOnDisk() && items.Baseline().maxStack == 99);
    fs::remove(path.string() + ".tmp");
    items.Save(peach);
    items.Open("Peach");
    CHECK(items.Baseline() == peach);
    std::ofstream(path, std::ios::app) << " ";
    CHECK(items.ChangedOnDisk());
    try { items.Save(peach); CHECK(false); } catch (const std::runtime_error&) {}
    items.Open("Peach");
    const auto file = dir / "Objects/Block.json";
    ObjectDesc object;
    object.id = "Block";
    object.interaction = InteractionSpec::Create(InteractionKind::Collect, "拾う", "Peach");
    CHECK(object.interaction->IsCollect() && !object.interaction->enabled);
    object.interaction->enabled = true;
    object.interaction->radius = 3.f;
    object.interaction->requireGrounded = true;
    const auto refs = CollectEventReferences(object);
    CHECK(refs.size() == 1 && refs[0].name == "Item.Collected" && refs[0].use == EventUse::Signal);
    PhaseDefinition phase;
    CHECK(!phase.CanConfigureInteraction("Object/AbsentNPC", ""));
    CHECK(phase.CanConfigureInteraction("Beacon1", "Beacon"));
    phase.SetInteractionEnabled("Object/Block", *object.interaction, false, "Object/Block");
    CHECK(!phase.InteractionEnabled("Block1", *object.interaction, "Object/Block"));
    phase.SetInteractionEnabled("Block1", *object.interaction, true, "Object/Block");
    CHECK(phase.InteractionEnabled("Block1", *object.interaction, "Object/Block"));
    phase.SetInteractionEnabled("Block1", *object.interaction, false, "Object/Block");
    CHECK(!phase.interactions.contains("Block1"));
    phase.SetInteractionEnabled("Object/Block", *object.interaction, true, "Object/Block");
    CHECK(phase.interactions.empty());
    SceneLayoutDesc placement;
    placement.npcs.push_back({.targetId = "Block1"});
    placement.companions.push_back({.targetId = "Block2"});
    placement.staticObjects.push_back({.targetId = "Block3"});
    CHECK(placement.NextTargetId("Object/Block") == "Block4");
    auto invalidSpec = *object.interaction;
    invalidSpec.itemId.clear();
    try { invalidSpec.ValidateCollect(); CHECK(false); } catch (const std::invalid_argument&) {}
    object.lights = {{.name = "Bulb"}, {.name = "Beam", .type = LocalLightType::Spot}};
    object.wall = true;
    object.boxScale = Vector3{2,1,1};
    object.offset = Vector3{1,0,0};
    object.boxOffset = Vector3{0,1,0};
    const primitive::Shape shapes[] = {
        primitive::Cube(2), primitive::Box{Vector3{1,2,3}}, primitive::Sphere{2}, primitive::Plane{2,3},
        primitive::Cylinder{2,4}, primitive::Cone{2,3}, primitive::Capsule{2,5}, primitive::Disk(2),
        primitive::Ring{1,2}, primitive::Grid{12,16,6,8}
    };
    for (auto shape : shapes)
    {
        object.primitive = PrimitiveDesc{shape, Vector3{.3f,1,.5f}, toy::PrimitiveDrawMode::Wire};
        object.Validate();
        CHECK(ParseObject(ObjectJson(object)) == object);
        SaveObject(DefinitionPaths(dir, {dir, {}}), file, object, {});
        CHECK(items.References().size() == 1);
        try { items.Delete(); CHECK(false); } catch (const std::runtime_error&) {}
        const auto restored = ReadObject(file);
        CHECK(restored.lights == object.lights);
        CHECK(restored.primitive == object.primitive && restored.wall);
        CHECK(ObjectJson(restored) == ObjectJson(object));
        if (shape == primitive::Shape{primitive::Cube(2)})
        {
            const auto box = restored.Bounds(restored.PrimitiveBounds());
            CHECK(box.min == Vector3(-1,0,-1) && box.max == Vector3(3,2,1));
        }
        fs::remove(file);
    }
    {
        const DefinitionPaths paths(dir, {dir, {}});
        auto shared = object;
        shared.primitive = PrimitiveDesc{};
        shared.useSceneRendering = true;
        SaveObject(paths, file, shared, {});
        const auto restored = ReadObject(file);
        CHECK(restored == shared);
        const auto json = nlohmann::json::parse(ObjectJson(restored));
        CHECK(!json.contains("toon") && !json.contains("outline"));
        auto local = restored;
        local.useSceneRendering = false;
        local.toon = true;
        local.outline = {1.02f, Vector3::UnitY, Vector3::UnitZ, 2.f};
        SaveObject(paths, file, local, &restored);
        CHECK(ReadObject(file) == local);
        fs::remove(file);
    }
    items.Delete();
    CHECK(!fs::exists(path));
    try { SaveObject(DefinitionPaths(dir, {dir, {}}), file, object); CHECK(false); }
    catch (const std::runtime_error&) {}
    std::string error;
    CHECK(!ParseSceneLayoutDocument("Layout.json", R"({"primitives":[]})", error));
    for (auto item : {
        R"("shape":"Sphere","radius":0)", R"("shape":"Sphere","radius":1,"height":2)",
        R"("shape":"Capsule","radius":1,"height":1)", R"("shape":"Ring","innerRadius":2,"outerRadius":1)",
        R"("shape":"Grid","width":3,"depth":3,"xDivisions":2.5,"zDivisions":2)",
        R"("shape":"Box","size":[1,1,1],"mode":"bad")", R"("shape":"Unknown")"})
    {
        auto json = nlohmann::json::parse(ObjectJson(object));
        json["primitive"] = nlohmann::json::parse(std::string("{") + item + "}");
        std::ofstream(file) << json;
        bool rejected = false;
        try { ReadObject(file); } catch (const std::exception&) { rejected = true; }
        CHECK(rejected);
    }
    object.primitive = PrimitiveDesc{};
    object.particles = {{.type = "Fire"}};
    auto invalid = object;
    invalid.texture = "Definitions/Textures/Tree.png";
    bool mixed = false;
    try { invalid.Validate(); } catch (const std::invalid_argument&) { mixed = true; }
    CHECK(mixed);
    const auto valid = nlohmann::json::parse(ObjectJson(object));
    auto shared = object;
    shared.useSceneRendering = true;
    shared.toon = false;
    shared.outline = {};
    CHECK(ParseObject(ObjectJson(shared)) == shared);
    auto conflict = valid;
    conflict["useSceneRendering"] = true;
    bool rejectedStyle{};
    try
    {
        ParseObject(conflict.dump());
    }
    catch (const std::invalid_argument&)
    {
        rejectedStyle = true;
    }
    CHECK(rejectedStyle);
    for (const char* pointer : {"", "/interaction", "/collider", "/sound", "/simpleShadow", "/outline", "/particles/0"})
    {
        auto json = valid;
        json[nlohmann::json::json_pointer(pointer)]["typo"] = 1;
        std::ofstream(file) << json;
        bool rejected = false;
        try { ReadObject(file); } catch (const std::invalid_argument&) { rejected = true; }
        CHECK(rejected);
    }
    fs::remove_all(dir);
}

void GameApplicationLifecycle()
{
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("Defaults_" + std::to_string(SDL_GetTicksNS()));
    const DefinitionPaths paths(root, {root / "Data", {}});
    const auto file = paths.Resolve(DefinitionPaths::Defaults());
    fs::create_directories(file.parent_path());
    fs::create_directories(root / "Assets");
    std::ofstream(root / "Assets/Defaults.json") << "invalid";
    CHECK(LoadProjectDefaults(paths) == ProjectDefaults{});
    CHECK(LoadProjectDefaults(DefinitionPaths(root, {})) == ProjectDefaults{});
    std::ofstream(file) << R"({"character":{"vision":{"fov":75}},"audio":{"volume":0.5}})";
    struct Room : IScene
    {
        int inputs = 0;
        void ProcessInput(const toy::InputState&) override { ++inputs; }
        bool Restart() { return RequestRestart(); }
    };
    struct App : GameApplication
    {
        App() : GameApplication("Example", "Example Game") {}
        using GameApplication::InitGame;
        using GameApplication::ProcessInput;
        using GameApplication::UpdateGame;
        using GameApplication::ShutdownGame;
        using GameApplication::GetGameWindowTitle;

        int created = 0;
        Room* room = nullptr;
        void ConfigureDefaults(ProjectDefaults& defaults) override
        {
            // 初期シーンの生成前も、設定と素材の参照先を切り替えない。
            try { GetAssetManager()->Unmount(toy::Mount::Definitions); CHECK(false); }
            catch (const std::logic_error&) {}
            CHECK(defaults.audio.volume == .5f);
            defaults.audio.volume = 0;
        }
        std::string ConfigureGame(GameFlow& flow) override
        {
            CHECK(ProjectDefinitions().Items() == ProjectDefinitions().Items());
            CHECK(flow.Defaults().audio.volume == 0);
            CHECK(flow.Defaults().character.vision.fov == 75);
            CHECK(!flow.RequestRestart());
            CHECK(flow.RegisterScene("Room", [this] {
                ++created;
                auto scene = std::make_unique<Room>();
                room = scene.get();
                return scene;
            }));
            return "Room";
        }
    };
    App app;
    CHECK(!app.GetApplicationUI());
    CHECK(std::string(app.GetGameWindowTitle()) == "Example Game");
    CHECK(std::filesystem::path(app.GetAssetManager()->GetAssetsPath()) == "Game/Example/Assets");
    CHECK(app.GetAssetManager()->SplitPath(toy::Mount::Definitions).first != toy::Mount::Definitions);
    paths.Mount(*app.GetAssetManager());
    app.InitGame();
    const auto* shared = &app.GetGameFlow().Defaults();
    CHECK(&app.room->Defaults() == shared);
    MenuDocument menus(paths);
    const MenuDesc child{.id="Child", .items={{"Back", "", true, MenuActionType::Close}}};
    const MenuDesc main{.id="Main", .items={{"Go", "Child", true, MenuActionType::OpenMenu}}};
    menus.Create(child.id);
    menus.Save(child);
    menus.Create(main.id);
    menus.Save(main);
    app.room->RequireMenu(main.id);
    const auto handler = [](const auto&, const auto&) {};
    auto native = child;
    native.id = "Native";
    CHECK(app.room->RegisterMenu(native, handler));
    const auto childFile = paths.Directory(DefinitionPaths::Menus) / "Child.json";
    std::ofstream(childFile) << "broken";
    CHECK(!app.room->ReloadDefinitions(SceneReloadScope::Menus));
    CHECK(!app.room->RegisterMenu(child, handler));
    auto revised = main;
    revised.items = child.items;
    menus.Save(revised);
    CHECK(app.room->ReloadDefinitions(SceneReloadScope::Menus));
    CHECK(app.room->RegisterMenu(child, handler));
    CHECK(!app.room->RegisterMenu(native, handler));
    CHECK(shared->audio.volume == 0);
    std::ofstream(file) << R"({"audio":{"volume":2}})";
    CHECK(app.created == 1 && !app.room->Restart());
    app.UpdateGame(2);
    app.ProcessInput({});
    CHECK(app.room->inputs == 1);
    auto* first = app.room;
    CHECK(first->Restart() && !first->Restart());
    for (int i = 0; i < 5; ++i)
    {
        app.UpdateGame(2);
    }
    CHECK(app.created == 2 && app.room->inputs == 0);
    CHECK(&app.room->Defaults() == shared && shared->character.vision.fov == 75);
    app.ShutdownGame();
    app.GetAssetManager()->Unmount(toy::Mount::Definitions);
    CHECK(!app.GetAssetManager()->FindMount(toy::Mount::Definitions));
    CHECK(!app.GetUIStack()->IsGamePaused());
    App invalid;
    paths.Mount(*invalid.GetAssetManager());
    bool rejected = false;
    try { invalid.InitGame(); }
    catch (const StartupError& e) { rejected = e.stage == "Defaults" && std::string(e.what()).find(file.string()) != std::string::npos; }
    CHECK(rejected && !invalid.GetGameFlow().HasScene("Room"));
    invalid.GetAssetManager()->Unmount(toy::Mount::Definitions);
    paths.Mount(*invalid.GetAssetManager());
    std::ofstream(file) << R"({"audio":{"volume":0.25}})";
    GameFlow standard(&invalid);
    CHECK(standard.Defaults() == ProjectDefaults{});
    GameFlow separate(&invalid, LoadProjectDefaults(paths));
    CHECK(separate.Defaults().audio.volume == .25f);
    Room preview;
    preview.Init({&invalid});
    CHECK(preview.Defaults() == separate.Defaults());
    std::ofstream(file) << "invalid";
    CHECK(separate.Defaults().audio.volume == .25f);
    CHECK(standard.Defaults() == ProjectDefaults{});
    preview.Unload();
    fs::remove_all(root);
}

void LayoutRotations()
{
    SceneLayoutDesc scene;
    scene.player.emplace();
    scene.grounds.push_back({.model = "Field.glb"});
    scene.npcs.push_back({.type = "Guide", .rotation = Quaternion(0, 1, 0, 0)});
    const auto json = SceneLayoutJson(scene);
    const auto parsed = ParseSceneLayout(json);
    CHECK(parsed.player->rotation.w == 1 && parsed.npcs.at(0).rotation.y == 1);

    auto root = nlohmann::json::parse(json);
    auto reject = [](const nlohmann::json& item, const char* location) {
        std::string error;
        CHECK(!ParseSceneLayoutDocument("Layout.json", item.dump(), error));
        CHECK(error.find(location) != std::string::npos && error.find("rotation") != std::string::npos);
    };
    root["player"]["rotation"] = {0, 0, 0, 0};
    reject(root, "player");
    root["player"]["rotation"] = {0, 0, 0, 1e-8};
    reject(root, "player");
    root["player"].erase("rotation");
    CHECK(ParseSceneLayout(root.dump()).player->rotation.w == 1);
    root["npcs"][0]["rotation"] = {0, 0, 0, 0};
    reject(root, "npcs[0]");
    root = nlohmann::json::parse(json);
    root["ground"][0]["rotation"] = {0, 0, 0, 0};
    reject(root, "ground[0]");

    scene.player->rotation = Quaternion(0, 0, 0, 0);
    bool rejected = false;
    try { SceneLayoutJson(scene); }
    catch (const std::invalid_argument&) { rejected = true; }
    CHECK(rejected);
}

void SceneDefinitionResolution()
{
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("SceneResolution_" + std::to_string(SDL_GetTicksNS()));
    const auto dir = root / "Levels/Room";
    fs::create_directories(dir);
    toy::AssetManager assets;
    assets.Mount(toy::Mount::Definitions, root, {{DefinitionPaths::Scenes, "Levels"}});
    SceneDefinitionResolver resolver(DefinitionPaths(assets), "Room");
    const auto layout = DefinitionPaths::SceneFileIn(dir, DefinitionPaths::SceneFile::Layout);
    SceneDefinitions empty;
    auto emptyDocument = resolver.ResolveWorld(empty, {});
    CHECK(empty.layout && emptyDocument && emptyDocument->isNew);
    CHECK(emptyDocument->path == layout.string() && !fs::exists(layout));

    std::ofstream(layout) << "broken";
    SceneDefinitions broken;
    resolver.ResolveWorld(broken, {});
    CHECK(!broken.layout && !broken.layoutError.empty() && broken.layoutPath == layout.string());
    SceneDefinitions code;
    code.layout.emplace().spawners.emplace_back();
    std::ofstream(root / "Difficulty.json") << R"({"active":"Hard","Hard":{"spawnPointRatio":0.5,"respawnTimeScale":2}})";
    auto codeDocument = resolver.ResolveWorld(code, {});
    CHECK(code.layout && !codeDocument && code.layoutError.empty());
    CHECK(code.difficulty.spawnPointRatio == .5 && code.difficulty.respawnTimeScale == 2);
    const SpawnDifficultyDesc overrideDifficulty{.75, 1.5f};
    resolver.ResolveWorld(code, overrideDifficulty);
    CHECK(code.difficulty == overrideDifficulty);

    std::ofstream(layout) << SceneLayoutJson({});
    SceneDefinitions invalidCode;
    invalidCode.layoutError = "invalid C++ layout";
    auto invalidCodeDocument = resolver.ResolveWorld(invalidCode, {});
    CHECK(!invalidCode.layout && !invalidCodeDocument && invalidCode.layoutError == "invalid C++ layout");
    SceneDefinitions loaded;
    auto loadedDocument = resolver.ResolveWorld(loaded, {});
    CHECK(loaded.layout && loadedDocument && !loadedDocument->isNew);
    const auto original = loadedDocument->desc.allowPause;
    loaded.layout->allowPause = !original;
    CHECK(loadedDocument->desc.allowPause == original);

    struct Room : IScene { Room() : IScene("Room") {} } room;
    toy::Application app;
    app.GetAssetManager()->Mount(toy::Mount::Definitions, root, {{DefinitionPaths::Scenes, "Levels"}});
    room.Init({&app});
    const auto snapshot = room.Paths();
    const auto other = root / "Other";
    fs::create_directories(other / "HUDs");
    std::ofstream(other / "HUDs/Room.json") << "broken";
    auto& manager = *app.GetAssetManager();
    const auto rejectsChange = [](auto action) {
        try { action(); }
        catch (const std::logic_error&) { return true; }
        return false;
    };
    snapshot.Mount(manager);
    CHECK(rejectsChange([&] { manager.Mount(toy::Mount::Definitions, other); }));
    CHECK(rejectsChange([&] { manager.Mount(toy::Mount::Definitions, root); }));
    CHECK(rejectsChange([&] { manager.Unmount(toy::Mount::Definitions); }));
    CHECK(rejectsChange([&] { DefinitionPaths(other, {other, {}}).Mount(manager); }));
    CHECK(manager.ResolveLogicalPath(DefinitionPaths::Scene("Room")) == dir);
    CHECK(manager.ResolvePath(toy::Mount::Assets, {}) == snapshot.Resolve("Assets"));
    CHECK(room.Paths().DataRoot() == root);
    CHECK(&snapshot.DataRoot() == &room.Paths().DataRoot());
    CHECK(room.ReloadDefinitions(toy::kit::SceneReloadScope::Hud));
    CHECK(room.ReloadDefinitions(SceneReloadScope::SpawnAssets));
    auto& editing = room.Editing();
    EnvironmentDocument env(room.Paths(), "Room", {});
    CHECK(&env.Paths().DataRoot() == &room.Paths().DataRoot());
    CHECK(env.CreatePreset("Evening", {}));
    CHECK(fs::exists(dir / "Environments/Evening.json"));
    CHECK(!fs::exists(other / "Scenes"));
    CHECK(editing.Layout() && editing.Layout()->path == layout.string());
    const SceneAudioDesc stop{.mode = BGMMode::Stop};
    CHECK(editing.SaveAudio(stop) && room.GetAudio().Settings() == stop);
    const auto copy = DefinitionPaths::ScenePath("Copy", DefinitionPaths::SceneFile::Audio);
    CHECK(editing.SaveAudioAs(copy.generic_string(), {}));
    CHECK(fs::exists(root / "Levels/Copy/Audio.json") && room.GetAudio().Settings() == stop);
    CHECK(!editing.SaveAudioAs(copy.generic_string(), stop));
    CHECK(!editing.SaveAudioAs(DefinitionPaths::Flow().generic_string(), stop));
    const auto file = DefinitionPaths::SceneFileIn(dir, DefinitionPaths::SceneFile::Audio);
    std::ofstream(file) << "broken";
    CHECK(!room.ReloadDefinitions(toy::kit::SceneReloadScope::Audio) && !editing.SaveAudio({}));
    CHECK(editing.Audio().Settings() == stop && room.GetAudio().Settings() == stop);
    std::ofstream(file) << SceneAudioJson({});
    CHECK(room.ReloadDefinitions(SceneReloadScope::SpawnAssets));
    CHECK(room.ReloadDefinitions(SceneReloadScope::Hud));
    CHECK(room.GetAudio().Settings() == stop);
    CHECK(room.ReloadDefinitions(SceneReloadScope::Audio) && room.GetAudio().Settings().mode == BGMMode::Continue);
    room.Unload();
    for (auto scope : {SceneReloadScope::SpawnAssets, SceneReloadScope::CurrentEnvironment,
                       SceneReloadScope::Audio, SceneReloadScope::Hud})
        CHECK(!room.ReloadDefinitions(scope));
    CHECK(!editing.Layout() && editing.Audio().Path().empty() && !editing.SaveAudio({}));
    CHECK(!fs::exists(other / "Scenes"));
    CHECK(snapshot.DataRoot() == root);
    manager.Mount(toy::Mount::Definitions, other);
    fs::remove(other / "HUDs/Room.json");
    room.Init({&app});
    CHECK(room.Paths().DataRoot() == other);
    CHECK(editing.SaveAudio(stop));
    CHECK(fs::exists(other / "Scenes/Room/Audio.json"));
    room.Unload();
    fs::remove_all(root);
}

void CodeLayout()
{
    struct Room : IScene
    {
        Room() : IScene("Room") {}
        void DefineEnvironment() override { SetAudio({.mode = BGMMode::Stop}); }
        void DefineUI() override
        {
            HudSlotDesc slot{.id = "Panel", .layout = {.size = Vector2(100, 40)}};
            SetHudLayout({"Room", {slot}});
            Hud().Bind("Panel", HudSlotType::Panel, {}, [](const toy::UIRect& rect, const std::string&) {
                CHECK(rect.size.x == 100 && rect.size.y == 40);
            });
        }
        void DefineWorld() override
        {
            SceneLayoutDesc layout;
            layout.markers.push_back({.id = "Start", .position = Vector3(1, 0, 2)});
            SetLayout(std::move(layout));
        }
        void OnLayoutLoaded() override
        {
            CHECK(FindMarker("Start") && FindMarker("Start")->position == Vector3(1, 0, 2));
            PhaseDesc phases;
            phases.initial = "Ready";
            phases.phases.emplace("Ready", PhaseDefinition{});
            SetPhases(std::move(phases));
        }
    };
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("CodeLayout_" + std::to_string(SDL_GetTicksNS()));
    const auto file = root / "Scenes/Room/Layout.json";
    fs::create_directories(file.parent_path());
    std::ofstream(file) << "broken";
    std::ofstream(file.parent_path() / "HUD.json") << "broken";
    std::ofstream(file.parent_path() / "Audio.json")
        << R"({"mode":"Continue","file":"","volume":0.5,"fadeInSec":0})";
    toy::Application app;
    app.GetAssetManager()->Mount(toy::Mount::Definitions, root);
    GameFlow flow(&app);
    CHECK(flow.RegisterScene<Room>("Room"));
    CHECK(flow.SetInitialScene("Room"));
    auto* room = flow.CurrentScene();
    CHECK(room && !room->LayoutBlocked() && room->FindMarker("Start"));
    CHECK(room->Phases().Current() == "Ready");
    CHECK(room->HasCodeHud() && room->CheckScene().empty());
    SceneLayoutDesc invalidLayout;
    invalidLayout.grounds.push_back({.planeSize = 0});
    EnvironmentDesc invalidEnvironment;
    invalidEnvironment.time.hour = 24;
    SceneAudioDesc invalidAudio{BGMMode::Play};
    HudLayoutDesc invalidHud;
    const auto issues = room->CheckScene({&invalidLayout, &invalidEnvironment, &invalidAudio, &invalidHud});
    CHECK(issues.size() == 4);
    CHECK(issues[0].find("planeSize") != std::string::npos);
    CHECK(issues[1].find("Environment") != std::string::npos);
    CHECK(issues[2].find("Audio") != std::string::npos);
    CHECK(!room->LayoutBlocked() && room->CheckScene().empty() && room->FindMarker("Start"));
    room->ReloadDefinitions(toy::kit::SceneReloadScope::Hud);
    auto& audio = room->GetAudio();
    CHECK(room->HasCodeAudio() && audio.Settings().mode == BGMMode::Stop);
    CHECK(!room->ReloadDefinitions(toy::kit::SceneReloadScope::Audio) && !room->Editing().SaveAudio({}));
    const auto* layout = room->GetSceneLayoutDesc();
    CHECK(layout && !room->Editing().Layout());
    static_assert(!std::is_invocable_v<decltype(SaveSceneLayout), const SceneLayoutDesc&, const std::string&>);
    CHECK(fs::file_size(file) == 6);
    flow.Shutdown();
    fs::remove_all(root);
}

template<class T>
concept HasEditorCoordinates = requires(T node) { node.x; node.y; };
static_assert(HasEditorCoordinates<FlowDocument::Node>);
static_assert(!HasEditorCoordinates<FlowDefinition::Node>);

void FlowFiles()
{
    namespace fs = std::filesystem;
    const auto sample = fs::path(__FILE__).parent_path().parent_path().parent_path()
        / "Game/OniTaiji/KitGear/GameFlow.json";
    auto flow = toy::kit::ReadFlowDocument(sample);
    const auto runtime = ReadFlow(sample);
    CHECK(ParseFlowDocument(FlowJson(flow)) == flow);
    CHECK(ParseFlow(FlowJson(flow)) == runtime);
    auto moved = flow;
    moved.scenes.at("Title").x += 100;
    moved.scenes.at("Title").y -= 50;
    CHECK(moved != flow && moved.Build() == runtime);
    CHECK(ParseFlowDocument(FlowJson(moved)) == moved);
    const auto dir = fs::temp_directory_path() / ("FlowTest_" + std::to_string(SDL_GetTicksNS()));
    const auto file = dir / "GameFlow.json";
    toy::kit::SaveFlow(DefinitionPaths(dir, {dir, {}}), flow, nullptr);
    auto original = toy::kit::ReadFlowDocument(file);
    SaveFlow(DefinitionPaths(dir, {dir, {}}),moved,&original);
    CHECK(ReadFlowDocument(file) == moved && ReadFlow(file) == runtime);
    bool conflict = false;
    try { SaveFlow(DefinitionPaths(dir, {dir, {}}),flow,&original); }
    catch (const std::runtime_error&) { conflict = true; }
    CHECK(conflict);
    original = moved;
    flow.initial = "Snow";
    toy::kit::SaveFlow(DefinitionPaths(dir, {dir, {}}), flow, &original);
    CHECK(toy::kit::ReadFlow(file).initial == "Snow");
    auto rejects = [](auto action) {
        try
        {
            action();
        }
        catch (const std::runtime_error&)
        {
            return true;
        }
        return false;
    };
    CHECK(rejects([&] { toy::kit::SaveFlow(DefinitionPaths(dir, {dir, {}}), original, &original); }));
    moved.scenes.at("Title").x = std::numeric_limits<float>::infinity();
    CHECK(rejects([&] { moved.Build(); }));
    CHECK(rejects([&] { SaveFlow(DefinitionPaths(dir, {dir, {}}),moved,&flow); }));
    CHECK(ReadFlowDocument(file) == flow);
    FlowDocument draft;
    draft.AddScene("Start", 10, 20);
    draft.AddScene("End", 20, 30);
    CHECK(draft.initial == "Start" && !draft.CanAddScene("Start"));
    CHECK(rejects([&] { draft.AddScene("Start", 0, 0); }));
    CHECK(!draft.CanAddScene("../bad"));
    draft.scenes.at("End").routes = {{{"Test.Retry"}, "Start"}, {{"Test.Loop"}, "End"}};
    draft.RemoveScene(draft.initial);
    CHECK(draft.initial.empty() && draft.scenes.size() == 1);
    CHECK(draft.scenes.at("End").routes.size() == 1);
    CHECK(rejects([&] { draft.Validate(); }));
    draft.initial = "End";
    draft.Validate();
    auto& routes = flow.scenes.at("Snow").routes;
    routes.push_back({{"Test.Route"}, "Unknown"});
    CHECK(rejects([&] { flow.Validate(); }));
    routes.back().target = "Title";
    routes.push_back({{"Test.Route"}, "Field"});
    CHECK(rejects([&] { flow.Validate(); }));
    fs::remove_all(dir);
}

void SceneFlowLifecycle()
{
    struct Room : IScene
    {
        Room() : IScene("Room") {}
    };
    struct Redirect : IScene
    {
        void SpawnCharacters() override { RequestChange("Alias"); }
    };
    using Event = GameFlow::SceneEvent;
    toy::Application app;
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("SceneId_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(root / "Scenes/Alias");
    SceneLayoutDesc layout;
    layout.markers.push_back({.id = "AliasOnly"});
    std::ofstream(root / "Scenes/Alias/Layout.json") << SceneLayoutJson(layout);
    app.GetAssetManager()->Mount(toy::Mount::Definitions, root);
    GameFlow flow(&app);
    CHECK(!flow.CurrentScene() && !flow.CanRequestChange() && !flow.IsSceneReady());
    CHECK(flow.RegisterScene<Room>("Alias"));
    flow.GetEventRegistry().Register({"Test.Ping"});
    auto oldSlot = flow.GetEventBus().ConnectSlot("Test.Ping", [](auto&) { CHECK(false); });
    CHECK(flow.RegisterScene<Redirect>("Redirect"));
    std::vector<Event> events;
    auto subscription = flow.SubscribeSceneEvents([&](Event event) {
        events.push_back(event);
        CHECK(flow.CurrentScene());
        CHECK(flow.IsSceneReady() == (event == Event::Ready));
        CHECK(flow.CanRequestChange() == (event != Event::Shutdown));
        if (event == Event::Shutdown)
        {
            CHECK(flow.CurrentRegisteredID() == "Alias");
            CHECK(!flow.RequestChange("Redirect"));
        }
    });
    CHECK(flow.SetInitialScene("Alias"));
    CHECK(flow.CurrentRegisteredID() == "Alias");
    CHECK(std::string(flow.CurrentScene()->GetSceneID()) == "Alias");
    CHECK(flow.CurrentScene()->FindMarker("AliasOnly"));
    auto reloaded = flow.CurrentScene()->CreateSceneReload();
    CHECK(reloaded && std::string(reloaded->GetSceneID()) == "Alias");
    CHECK(!flow.IsSceneReady() && flow.CanRequestChange() && events.empty());
    flow.Update(2);
    CHECK(!flow.RequestChange("Missing"));
    CHECK(flow.RequestRestart() && !flow.RequestRestart());
    flow.GetEventBus().EmitSignal("Test.Ping");
    CHECK(flow.RequestChange("Redirect"));
    CHECK((events == std::vector{Event::Ready, Event::ChangeAccepted}));
    for (int i = 0; i < 3; ++i)
    {
        flow.Update(2);
    }
    CHECK(!flow.CurrentScene() && flow.CurrentRegisteredID().empty() && flow.CanRequestChange());
    flow.Update(2);
    flow.Update(2);
    CHECK(!oldSlot.Connected());
    CHECK(flow.CurrentRegisteredID() == "Redirect" && !flow.IsSceneReady());
    CHECK((events == std::vector{Event::Ready, Event::ChangeAccepted, Event::ChangeAccepted}));
    for (int i = 0; i < 5; ++i)
    {
        flow.Update(2);
    }
    flow.Shutdown();
    flow.Shutdown();
    CHECK((events == std::vector{Event::Ready, Event::ChangeAccepted, Event::ChangeAccepted,
                                 Event::Ready, Event::Shutdown}));
    CHECK(!flow.CurrentScene() && !flow.CanRequestChange());
    CHECK(!flow.SubscribeSceneEvents([](Event) {}));

    GameFlow direct(&app);
    auto detached = direct.SubscribeSceneEvents([&](Event event) { events.push_back(event); });
    detached.reset();
    direct.SetInitialScene(std::make_unique<Room>());
    direct.Update(2);
    CHECK(std::string(direct.CurrentScene()->GetSceneID()) == "Room");
    CHECK(direct.IsSceneReady() && direct.CurrentRegisteredID().empty() && !direct.RequestRestart());
    direct.RequestChange(std::make_unique<IScene>());
    for (int i = 0; i < 5; ++i)
    {
        direct.Update(2);
    }
    CHECK(direct.IsSceneReady() && std::string(direct.CurrentScene()->GetSceneID()).empty());
    direct.Shutdown();
    fs::remove_all(root);
    CHECK(events.size() == 5);
}

void InteractionSelection()
{
    toy::Application app;
    Body player(app), first(app), second(app);
    first.SetPosition(Vector3{3, 0, 0});
    second.SetPosition(Vector3{0, 0, -3});
    EventBus bus;
    bus.Registry().Register({"Test.Open"});
    auto* trigger = first.CreateEventTrigger(bus, {.event = bus.Registry().Make("Test.Open"), .once = true});
    InteractionList items;
    int selected = 0;
    items.Add(first, {.radius = 3, .prompt = "Open", .available = [trigger] { return trigger->CanFire(); },
                      .onInteract = [&] { CHECK(trigger->Fire()); selected = 1; }});
    items.Add(second, {.radius = 3, .prompt = "Talk", .onInteract = [&] { selected = 2; }});
    CHECK(!items.Find(nullptr));
    CHECK(items.Find(&player)->prompt == "Open"); // 境界を含み、同距離なら登録順
    second.SetPosition(Vector3{0, 0, -1});
    CHECK(items.Find(&player)->prompt == "Talk");
    CHECK(items.TryInteract(&player) && selected == 2);
    second.SetPosition(Vector3{0, 0, -3});
    CHECK(items.Hint(&player)->prompt == "Open");
    trigger->SetEnabled(false);
    selected = 0;
    CHECK(!items.TryInteract(&player) && selected == 0);
    CHECK(items.Find(&player)->prompt == "Talk");
    trigger->SetEnabled(true);
    CHECK(items.TryInteract(&player) && selected == 1);
    CHECK(items.Find(&player)->prompt == "Talk");
    second.defeated = true;
    CHECK(!items.TryInteract(&player));
    second.defeated = false;
    player.defeated = true;
    CHECK(!items.Find(&player));
    player.defeated = false;
    second.SetPosition(Vector3{0, 0, -4});
    CHECK(!items.TryInteract(&player) && selected == 1);
    CHECK(!items.Find(&player));
    {
        Body transient(app);
        items.Add(transient, {.prompt = "Temporary", .onInteract = [] {}});
        CHECK(items.Find(&player)->prompt == "Temporary");
    }
    CHECK(!items.TryInteract(&player));
    second.SetPosition(Vector3::Zero);
    second.Despawn();
    CHECK(!items.Find(&player));
}

void SimultaneousEvents(bool fromDocument)
{
    struct Room : IScene
    {
        void DefineWorld() override
        {
            PhaseDesc doc{.initial = "Fight"};
            doc.phases["Fight"].transitions = {{"Talk", {"Character.Died", {{"role","Enemy"}}}}};
            doc.phases["Talk"].transitions = {{"Fight", {"Character.Died", {{"role","Enemy"}}}}};
            SetPhases(std::move(doc));
        }
    };
    toy::Application app;
    GameFlow flow(&app);
    CHECK(flow.RegisterScene<Room>("Room") && flow.RegisterScene<IScene>("Title"));
    FlowDefinition definition{.initial="Room"};
    definition.scenes["Room"].routes = {{{"Character.Died", {{"role","Player"}}}, "Title"}};
    definition.scenes["Title"] = {};
    if (fromDocument)
    {
        FlowDocument document;
        document.AddScene("Room",100,200);
        document.AddScene("Title",300,400);
        document.scenes.at("Room").routes = definition.scenes.at("Room").routes;
        const auto parsed = ParseFlow(FlowJson(document));
        CHECK(parsed == definition);
        definition = parsed;
    }
    auto& bus = flow.GetEventBus();
    std::vector<std::string> exits;
    auto phase = bus.ConnectSlot("Phase.Exited", [&](const Event& e) {
        exits.push_back(std::get<std::string>(e.payload.at("phaseId")));
    });
    auto scene = bus.ConnectSlot("Scene.Exited", [&](auto&) { exits.push_back("Room"); }, EventScope::Game);
    CHECK(flow.StartFlow(definition));
    flow.Update(2);
    flow.EmitSignal("Character.Died", {{"role","Enemy"}});
    flow.EmitSignal("Character.Died", {{"role","Enemy"}});
    flow.EmitSignal("Character.Died", {{"role","Player"}});
    flow.Update(.01f);
    CHECK(!flow.IsSceneReady());
    for (int i = 0; i < 5; ++i) flow.Update(2);
    CHECK(flow.CurrentRegisteredID() == "Title");
    CHECK((exits == std::vector<std::string>{"Fight","Talk","Room"}));
    flow.Shutdown();
}

void ProgressEvents()
{
    struct Room : IScene
    {
        void DefineWorld() override
        {
            PhaseDesc doc{.initial = "First"};
            doc.phases["First"].transitions = {{"Second", {"Character.Died", {{"role","Enemy"}}, 2}}};
            doc.phases["Second"].transitions = {{"First", {"Character.Died", {{"role","Enemy"}}}}};
            SetPhases(std::move(doc));
        }
    };
    toy::Application app;
    GameFlow flow(&app);
    CHECK(flow.RegisterScene<Room>("Room") && flow.RegisterScene<IScene>("End"));
    FlowDefinition definition{.initial="Room"};
    definition.scenes["Room"].routes = {
        {{"Character.Died", {{"role","Enemy"}}, 3}, "End"},
        {{"Item.Collected", {{"itemId","Key"}}, 2}, "End"}};
    definition.scenes["End"] = {};
    auto& bus = flow.GetEventBus();
    int deaths = 0, exits = 0;
    std::vector<std::string> phases;
    auto died = bus.ConnectSlot("Character.Died", [&](auto&) { ++deaths; });
    auto entered = bus.ConnectSlot("Phase.Entered", [&](const Event& e) {
        phases.push_back(std::get<std::string>(e.payload.at("phaseId")));
    });
    auto left = bus.ConnectSlot("Scene.Exited", [&](auto&) { ++exits; }, EventScope::Game);
    CHECK(flow.StartFlow(definition));
    flow.Update(2);
    auto tick = [&] { flow.Update(.01f); };
    auto kill = [&] { flow.EmitSignal("Character.Died", {{"role","Enemy"}}); };
    tick();
    CHECK(phases == std::vector<std::string>{"First"});
    // 同じバッチの残りは新しい Phase の遷移条件に数えない。
    kill(); kill(); kill();
    CHECK(deaths == 0);
    tick();
    CHECK(deaths == 3 && flow.IsSceneReady());
    tick();
    CHECK((phases == std::vector<std::string>{"First","Second"}));
    kill();
    tick();
    tick();
    CHECK(phases.back() == "First" && flow.IsSceneReady());
    flow.EmitSignal("Item.Collected", {{"itemId","Key"}});
    flow.EmitSignal("Item.Collected", {{"itemId","Coin"}});
    tick();
    CHECK(flow.IsSceneReady());
    flow.EmitSignal("Item.Collected", {{"itemId","Key"}});
    tick();
    CHECK(!flow.IsSceneReady());
    for (int i = 0; i < 5; ++i) flow.Update(2);
    CHECK(flow.CurrentRegisteredID() == "End" && exits == 1);
    flow.Shutdown();
    CHECK(exits == 2);
}

void PhaseNPCs(bool useCode)
{
    struct Room : IScene
    {
        Room() : IScene("Room") {}
        using IScene::EmitSignal;
        bool useCode = false;
        void DefineWorld() override
        {
            RegisterNPC("Guide", [](toy::Application* app, const Vector3&, Prefab*) {
                return std::make_unique<Agent<Body>>(app,nullptr);
            });
            OnNPCSpawned("Guide", [this](Prefab& body) { guides.push_back(body.GetTargetHandle()); });
            SceneLayoutDesc layout;
            if (useCode)
            {
                PhaseDesc doc;
                doc.initial = "A";
                auto& a = doc.phases["A"];
                auto& b = doc.phases["B"];
                auto& c = doc.phases["C"];
                a.npcs["West"] = b.npcs["West"] = NPCState::Present;
                b.npcs["East"] = c.npcs["East"] = NPCState::Present;
                a.transitions = c.transitions = {{"B", {"Test.Next"}}};
                b.transitions.push_back({"C", {"Test.Next"}});
                SetPhases(std::move(doc));
            }
            layout.npcs.push_back({.type="Guide", .targetId="West"});
            layout.npcs.push_back({.type="Guide", .targetId="East"});
            SetLayout(std::move(layout));
        }
        std::vector<TargetHandle> guides;
    };
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("PhaseNPCs_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(root / "Scenes/Room");
    std::ofstream(root / "Scenes/Room/Phases.json") << R"({"initial":"A","phases":{
        "A":{"type":"Gameplay","npcs":{"West":"Present"},"transitions":[{"event":"Test.Next","next":"B"}]},
        "B":{"type":"Gameplay","npcs":{"West":"Present","East":"Present"},"transitions":[{"event":"Test.Next","next":"C"}]},
        "C":{"type":"Gameplay","npcs":{"East":"Present"},"transitions":[{"event":"Test.Next","next":"B"}]}
    }})";
    if (useCode)
    {
        std::ofstream(root / "Scenes/Room/Phases.json") << "broken";
    }
    toy::Application app;
    app.GetAssetManager()->Mount(toy::Mount::Definitions, root);
    GameFlow flow(&app);
    flow.GetEventRegistry().Register({"Test.Next"});
    CHECK(flow.RegisterScene("Room", [useCode] {
        auto scene = std::make_unique<Room>();
        scene->useCode = useCode;
        return scene;
    }));
    CHECK(flow.SetInitialScene("Room"));
    flow.Update(2.f);
    auto* room = dynamic_cast<Room*>(flow.CurrentScene());
    CHECK(room && room->guides.size() == 1);
    auto next = [&] {
        room->EmitSignal("Test.Next");
        flow.Update(.1f);
    };
    next();
    CHECK(room->guides.size() == 2 && room->guides[0].Resolve()->IsActive());
    next();
    CHECK(room->guides[0].Resolve()->IsDespawned() && room->guides[1].Resolve()->IsActive());
    app.GetActorManager()->Update(.1f,false);
    next();
    CHECK(room->guides.size() == 3 && !room->guides[0].Resolve());
    CHECK(room->guides[1].Resolve()->IsActive() && room->guides[2].Resolve()->IsActive());
    fs::remove_all(root);
}

void ManagedPlayer()
{
    struct Recorder : IBehavior
    {
        std::string& log;
        char id;
        Recorder(std::string& log, char id) : log(log), id(id) {}
        void OnInput(Prefab&, const toy::InputState&) override { log += 'I'; }
        void OnUpdate(Prefab&, float) override { log += id; }
    };
    struct Room : IScene
    {
        std::string log;
        TargetHandle player, npc;
        Cooldown effect;
        bool ready = true;
        using IScene::ProcessPlayerInput;
        using IScene::CurrentInteraction;
        void SpawnCharacters() override
        {
            CHECK(!SetPlayer(std::unique_ptr<Agent<Body>>{}));
            auto* body = SetPlayer(std::make_unique<Agent<Body>>(GetApp(), std::make_unique<Recorder>(log, 'P')));
            CHECK(body);
            player = body->GetTargetHandle();
            CHECK(!SetPlayer(std::make_unique<Agent<Body>>(GetApp(), nullptr)));
        }
        void DefineWorld() override
        {
            RegisterNPC("Guide", [this](toy::Application* app, const Vector3&, Prefab* target) {
                CHECK(target && target == player.Resolve());
                auto guide = std::make_unique<Agent<Body>>(app, std::make_unique<Recorder>(log, 'N'));
                npc = guide->GetBody().GetTargetHandle();
                RegisterInteraction(guide->GetBody(), {
                    .prompt = "Talk", .available = [this] { return ready; },
                    .onInteract = [this] { log += 'T'; }
                });
                return guide;
            });
        }
        bool mPlacedBeforeUI{};
        void OnCharactersPlaced() override
        {
            CHECK(player.Resolve());
            mPlacedBeforeUI = true;
        }
        void DefineUI() override
        {
            CHECK(mPlacedBeforeUI);
            const PlacementDesc placement{.type = "Guide", .position = Vector3(1, 0, 0)};
            NPCs().at("Guide")(placement);
        }
        void Update(float dt) override { log += 'S'; effect.Update(dt); }
        void UnloadScene() override
        {
            CHECK(!player.Resolve() && !npc.Resolve() && !CurrentInteraction());
        }
    };
    toy::Application app;
    // 従来の登録では所有も入力・更新もゲーム側に残る。
    struct Borrowed : IScene
    {
        using IScene::SetCharacterPlayer;
        using IScene::SetPlayer;
    } borrowed;
    std::string log;
    Agent<Body> external(&app, std::make_unique<Recorder>(log, 'P'));
    borrowed.Init({&app});
    borrowed.SetCharacterPlayer(external.GetBody());
    CHECK(!borrowed.SetPlayer(std::make_unique<Agent<Body>>(&app, nullptr)));
    borrowed.ProcessInput({});
    borrowed.Tick(.1f);
    borrowed.Unload();
    CHECK(log.empty() && external.GetBody().GetTargetHandle().Resolve());

    GameFlow flow(&app);
    Room* room = nullptr;
    auto create = [&] {
        auto scene = std::make_unique<Room>();
        room = scene.get();
        return scene;
    };
    CHECK(flow.RegisterScene("Field", create));
    CHECK(flow.RegisterScene("Snow", create));
    CHECK(flow.RegisterScene<IScene>("Title"));
    CHECK(flow.SetInitialScene("Field"));
    flow.Update(2.f);
    const toy::InputState input{};
    flow.ProcessInput(input);
    flow.Update(.1f);
    CHECK(room->log == "IPSN"); // 入力、プレイヤー、シーン、NPC が各1回
    CHECK(room->CurrentInteraction()->prompt == "Talk");
    room->ProcessPlayerInput(input, true);
    CHECK(room->log == "IPSNT"); // 会話開始時はジャンプに流さない
    room->ready = false;
    CHECK(!room->CurrentInteraction());
    room->ProcessPlayerInput(input, true);
    CHECK(room->log == "IPSNTI");
    room->effect.Start(1.5f);
    toy::UIScreen pause(&app);
    pause.SetPausesGame(true);
    pause.Show();
    flow.ProcessInput(input);
    flow.Update(10.f);
    CHECK(room->log == "IPSNTI");
    CHECK(room->effect.IsActive() && room->effect.Progress() == 0);
    pause.Hide();
    flow.Update(.75f);
    CHECK(room->effect.Progress() == .5f);

    auto change = [&](const char* name) {
        CHECK(flow.RequestChange(name));
        for (int i = 0; i < 5; ++i)
        {
            flow.Update(2.f);
        }
    };
    for (const char* name : {"Snow", "Field"})
    {
        const auto previous = room->player;
        change(name);
        CHECK(!previous.Resolve() && room->player.Resolve());
        room->log.clear();
        flow.ProcessInput(input);
        flow.Update(.1f);
        CHECK(room->log == "IPSN");
    }
    const auto dead = room->player;
    static_cast<Body*>(dead.Resolve())->defeated = true;
    CHECK(!room->CurrentInteraction());
    change("Title");
    CHECK(!dead.Resolve());
    change("Field");
    CHECK(room->CurrentInteraction());
    flow.Shutdown();
}

void SceneActorLifetime()
{
    struct Scene : IScene
    {
        Vector3 position = Vector3::Zero;
        toy::ActorHandle first, second;
        void DefineWorld() override
        {
            auto* actor = CreateActor<toy::Actor>();
            first = actor->GetHandle();
            BindPreview(position, actor);
            second = CreateActor<toy::Actor>()->GetHandle();
        }
    };
    toy::Application app;
    auto* manager = app.GetActorManager();
    Scene scene;
    scene.Init({&app});
    const auto* preview = scene.FindPreviewTarget(scene.position);
    CHECK(preview && preview->actor.Resolve() == scene.first.Resolve());
    scene.first.Resolve()->DestroyActor();
    CHECK(!scene.first.Resolve() && !scene.FindPreviewTarget(scene.position));
    manager->Finalize();
    preview->set({Vector3::Zero, Quaternion::Identity, 2});
    CHECK(!scene.FindPreviewTarget(scene.position));
    const auto other = manager->Create<toy::Actor>()->GetHandle();
    CHECK(scene.second.Resolve());
    scene.Unload();
    CHECK(!scene.second.Resolve() && other.Resolve());
    manager->Finalize();
    CHECK(manager->GetCount() == 1 && other.Resolve());
}

void DirectionLifecycle()
{
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("Direction_" + std::to_string(SDL_GetTicksNS()));
    const DefinitionPaths paths(root, {root / "Data", {}});
    fs::create_directories(paths.Resolve(DefinitionPaths::Scene("Arena")));
    DirectionDocument document(paths, "Arena");
    CHECK(!document.Exists());
    DirectionDesc data;
    auto& cut = data.cuts["Reveal"];
    cut.shots = {ShotDesc{}, ShotDesc{}};
    cut.cues["Flash"] = 2.f;
    data.battles["Boss"].transitionPercent = 35;
    document.Save(data);
    DirectionDocument second(paths, "Arena");
    CHECK(second.Baseline() == data && !document.ChangedOnDisk());
    CHECK(data.battles.at("Boss").TransitionHP(101) == 35);
    cut.shots[0].duration = 3.f;
    second.Save(data);
    CHECK(document.ChangedOnDisk());
    try
    {
        document.Save(document.Baseline());
        CHECK(false);
    }
    catch (const std::runtime_error&)
    {
    }
    CHECK(DirectionDocument(paths, "Arena").Baseline() == data);
    cut.cues["Flash"] = 10.f;
    try
    {
        second.Save(data);
        CHECK(false);
    }
    catch (const std::invalid_argument&)
    {
    }
    CHECK(!second.ChangedOnDisk());
    SceneLayoutDesc layout;
    layout.staticObjects = {{.targetId = "Table"}, {.targetId = "Petal"}};
    cut.origin = "Table";
    cut.cues = {{"Fall", 1.f}, {"Land", 2.f}, {"Rest", 3.f}};
    cut.parallel["Drop"] = {"Fall", "Land", "Petal"};
    cut.parallel["Still"] = {"Land", "Rest", "Petal"};
    DirectionDocument::Validate(data, &layout);
    const auto invalid = [&]()
    {
        try
        {
            DirectionDocument::Validate(data, &layout);
            CHECK(false);
        }
        catch (const std::invalid_argument&)
        {
        }
    };
    cut.parallel["Still"].begin = "Fall";
    invalid();
    cut.parallel["Still"].begin = "Missing";
    invalid();
    cut.parallel["Still"].begin = "Land";
    cut.cues["Land"] = 1.f;
    invalid();
    cut.cues["Land"] = .5f;
    invalid();
    cut.cues["Land"] = 2.f;
    cut.parallel["Drop"].target = "Missing";
    invalid();
    cut.parallel["Drop"].target = "Petal";
    cut.origin = "Missing";
    invalid();
    fs::remove_all(root);
}

void QuestLifecycle()
{
    QuestProgress quest;
    constexpr std::array goals{
        QuestObjective{"A", "Inspect", "First", 1.f},
        QuestObjective{"B", "Talk", "Second", 2.f, true}};
    auto locate = [](const char*)
    {
        return Vector3(1.f, 7.f, 0.f);
    };
    CHECK(quest.Next(goals) == 0 && quest.Nearby(goals, Vector3::Zero, locate) == 0);
    CHECK(quest.Complete("A") && !quest.Complete("A"));
    CHECK(quest.Nearby(goals, Vector3::Zero, locate) == 1);
    quest.Clear();
    CHECK(quest.Nearby(goals, Vector3(-1, 0, 0), locate) == 1);
    CHECK(quest.Complete("B") && !quest.Next(goals) && !quest.Nearby(goals, Vector3::Zero, locate));
}

void SaveLifecycle()
{
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / ("SaveSlot_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(dir);
    const auto file = dir / "entry.json";
    SaveData data{{"Village", "Found", {"First"}}, {{"Peach", 2}}};
    WriteSave(file, data);
    CHECK(ReadSave(file) == data);
    data.progress.Set("New");
    WriteSave(file, data);
    CHECK(ReadSave(file) == data);
    data.items.front().count = 0;
    try
    {
        WriteSave(file, data);
        CHECK(false);
    }
    catch (const std::invalid_argument&)
    {
    }
    CHECK(ReadSave(file).items.front().count == 2);
    fs::remove_all(dir);
}

void EncounterLifecycle()
{
    toy::Application app;
    EnemyWave wave;
    CHECK(!wave.TryClear());
    Body first(app), second(app);
    CHECK(wave.Track(first) && !wave.Track(first));
    CHECK(wave.Track(second) && wave.Remaining() == 2);
    first.defeated = true;
    CHECK(wave.Remaining() == 1 && !wave.TryClear());
    second.defeated = true;
    CHECK(wave.Remaining() == 0);
    // 補充が止まるまでは、全滅した次のフレームにも増援を登録できる。
    {
        Body reinforcement(app);
        CHECK(wave.Track(reinforcement));
        CHECK(wave.Members().size() == 1 && wave.Remaining() == 1);
        CHECK(!wave.TryClear());
    }
    CHECK(wave.TryClear() && !wave.TryClear());
    Body next(app);
    CHECK(!wave.Track(next));
    wave.Reset();
    CHECK(!wave.TryClear() && wave.Track(next));

    BossEncounter boss;
    CHECK(!boss.Matches({}) && boss.HasLeft());
    CHECK(!boss.MissingFor(.5f, 1.f));
    CHECK(boss.MissingFor(.5f, 1.f));
    boss.Reset();
    CHECK(!boss.MissingFor(.5f, 1.f));
}

void PartyLifecycle()
{
    auto label = [](const Character&) -> std::string
    {
        return "unused";
    };
    const auto empty = menu::PartyTargets({}, "Test", label, label);
    CHECK(empty.status == "Test" && empty.entries.empty());
    PartyRoster<std::string> roster;
    CHECK(roster.Recruit("A") && !roster.Recruit("A"));
    CHECK(roster.Has("A") && roster.Members().size() == 1);
    CHECK(roster.Dismiss("A") && !roster.Has("A"));
    CHECK(roster.Recruit("A"));
    roster.Clear();
    CHECK(roster.Members().empty());

    PartyDeployment deployment;
    PlacementDesc placement;
    placement.type = "Ally";
    placement.position = Vector3(3, 0, 1);
    std::vector<PlacementDesc> spawned;
    auto spawn = [&](const PlacementDesc& item)
    {
        spawned.push_back(item);
    };
    CHECK(!deployment.Reserve(placement, spawn));
    placement.targetId = "A";
    CHECK(deployment.Reserve(placement, spawn));
    CHECK(!deployment.Reserve(placement, spawn));
    placement.targetId = "B";
    CHECK(deployment.Reserve(placement, spawn));
    CHECK(deployment.Pending("A") && deployment.Deploy("A", Vector3::Zero));
    CHECK(!deployment.Pending("A") && !deployment.Deploy("A"));
    CHECK(spawned.size() == 1 && spawned.front().position.IsZero());
    int restored{};
    deployment.RestoreDefeated([](const std::string& id)
    {
        CHECK(id == "A");
        return true;
    }, [&](const std::string& id)
    {
        CHECK(id == "A");
        ++restored;
    });
    CHECK(restored == 1 && spawned.size() == 2 && deployment.Pending("B"));
    CHECK((spawned.back().position - placement.position).IsZero());
    deployment.Clear();
    CHECK(!deployment.Deploy("B"));
}

void CutsceneLifecycle()
{
    toy::Application app;
    toy::VKRenderer renderer;
    app.GetCameraManager()->BindOutput(&renderer);
    app.GetCameraManager()->SetManualView(Matrix4::CreateLookAt(Vector3(0, 2, -8), Vector3::Zero, Vector3::UnitY));
    auto& camera = *app.GetCameraManager();
    toy::CameraManager::ViewID view{};
    cutscene::Cutscene scene;
    CHECK(scene.BeginPhase("First"));
    scene.Wait(1.f);
    CHECK(!scene.BeginPhase("First"));
    CHECK(!scene.Update(.5f, camera, view));
    CHECK(scene.BeginPhase("Second") && !scene.Started() && scene.Elapsed() == 0.f);
    scene.Cancel(camera, view);
    CHECK(scene.Phase().empty());
    int cues{};
    bool closed{};
    float progress{};
    scene.Shot(Vector3(1, 2, 3), Vector3::Zero, .5f)
        .Do([&]() { ++cues; })
        .Wait(.5f)
        .Shot(Vector3(2, 3, 4), Vector3::Zero, 1.f)
        .Do([&]() { ++cues; })
        .WaitUntil([&]() { return closed; })
        .Tween(1.f, [&](float t) { progress = t; })
        .Do([&]() { ++cues; });
    CHECK(!scene.Update(0.f, camera, view));
    CHECK(scene.Playing() && view && cues == 1);
    const auto first = view;
    CHECK(!scene.Update(2.f, camera, view));
    CHECK(view == first && cues == 2 && scene.Elapsed() == .5f);
    CHECK(!scene.Update(.5f, camera, view) && cues == 2);
    closed = true;
    CHECK(!scene.Update(.25f, camera, view) && progress == .25f);
    CHECK(scene.Update(2.f, camera, view));
    CHECK(progress == 1.f && cues == 3 && !scene.Playing());
    CHECK(!scene.Update(2.f, camera, view) && cues == 3);
    cutscene::CancelView(camera, view);
    cutscene::CancelView(camera, view);
    CHECK(!view && !camera.HasTemporaryView());
    scene.Reset();
    scene.Wait(.5f).Do([&]() { ++cues; }).Wait(.25f).Do([&]() { ++cues; });
    CHECK(scene.Update(1.f, camera, view) && cues == 5);
    scene.Reset();
    std::string order;
    cutscene::Cutscene a, b;
    a.Wait(.5f).Do([&]() { order += "B"; }).Wait(.5f);
    b.Wait(.25f).Do([&]() { order += "A"; }).Wait(.5f).Do([&]() { order += "C"; });
    const Vector3 eye(3, 4, 5);
    scene.Shot(eye, Vector3::Zero, 1.f).Parallel({a, b}).HoldView();
    CHECK(!scene.Update(.25f, camera, view));
    CHECK(camera.TemporaryViewWeight(view) < .5f);
    CHECK(scene.Update(2.f, camera, view));
    CHECK(order == "ABC" && scene.Elapsed() == 1.f && !view);
    CHECK((renderer.GetCameraPosition() - eye).Length() < .001f);
    scene.Reset();
    scene.Shot(Vector3(2, 3, 4), Vector3::Zero, 0.f).ReturnView(.5f);
    CHECK(scene.Update(1.f, camera, view) && !view && !camera.HasTemporaryView());
    scene.Reset();
    scene.Wait(1.f).Do([&]() { ++cues; });
    CHECK(scene.Skip([&]() { order += "D"; }));
    CHECK(!scene.Skip([&]() { order += "D"; }) && order == "ABCD");
    CHECK(!scene.Update(2.f, camera, view) && cues == 5);
    scene.Reset();
    bool locked{true};
    scene.Shot(eye, Vector3::Zero, 1.f).Wait(1.f).Do([&]() { ++cues; });
    CHECK(!scene.Update(.5f, camera, view));
    scene.Cancel(camera, view, [&]() { locked = false; });
    CHECK(!scene.Update(2.f, camera, view) && cues == 5);
    CHECK(!locked && !view && !camera.HasTemporaryView() && !scene.Started());
    scene.Wait(1.f).Do([&]() { ++cues; });
    CHECK(!scene.Update(.5f, camera, view));
    scene.Reset();
    CHECK(!scene.Started() && scene.Elapsed() == 0.f && cues == 5);
    scene.Do([&]()
    {
        try
        {
            scene.Reset();
            CHECK(false);
        }
        catch (const std::logic_error&)
        {
        }
    });
    CHECK(scene.Update(0.f, camera, view));
    scene.Reset();
    try
    {
        scene.Wait(-1.f);
        CHECK(false);
    }
    catch (const std::invalid_argument&)
    {
    }
}

void DialogueShotLifecycle()
{
    toy::Application app;
    toy::VKRenderer renderer;
    app.GetCameraManager()->BindOutput(&renderer);
    app.GetCameraManager()->SetManualView(Matrix4::CreateLookAt(Vector3(0, 2, -8), Vector3::Zero, Vector3::UnitY));
    auto& camera = *app.GetCameraManager();
    auto view = camera.BeginTemporaryView(Vector3(1, 2, 3), Vector3::Zero, 0.f);
    CHECK(camera.CancelTemporaryView(view));
    auto next = camera.BeginTemporaryView(Vector3(1, 2, 4), Vector3::Zero, 0.f);
    CHECK(cutscene::UpdateView(camera, view, .1f) == toy::CameraManager::ViewState::Inactive);
    CHECK(!view && next && camera.HasTemporaryView());
    CHECK(camera.ReturnTemporaryView(next, .5f));
    CHECK(cutscene::UpdateView(camera, next, .25f) == toy::CameraManager::ViewState::Returning);
    CHECK(next && cutscene::UpdateView(camera, next, .25f) == toy::CameraManager::ViewState::Restored);
    CHECK(!next);
    Body first(app), bystander(app);
    first.SetPosition(Vector3(-1, 0, 0));
    const auto original = first.GetForward();
    DialogueShot shot(&app);
    int completed = 0;
    {
        Body second(app);
        second.SetPosition(Vector3(1, 1, 0));
        CHECK(!shot.Begin(first, first));
        CHECK(shot.Begin(first, second));
        CHECK(!shot.Begin(first, second));
        CHECK(shot.IsPlaying() && app.GetUIStack()->IsGamePaused());
        CHECK(app.GetUIStack()->ProcessInput(toy::InputState{}));
        shot.OnUpdate(.3f);
        CHECK(Vector3::Dot(first.GetForward(), Vector3::UnitX) > .999f);
        CHECK(Vector3::Dot(second.GetForward(), Vector3::UnitX) < -.999f);
        shot.OnUpdate(.3f);
        const float beforeHold = first.pausedIdleTime;
        shot.OnUpdate(.25f);
        CHECK(beforeHold > 0.f && first.pausedIdleTime > beforeHold);
        CHECK(second.pausedIdleTime == first.pausedIdleTime && bystander.pausedIdleTime == 0.f);
        shot.Return([&] {
            CHECK(!shot.IsPlaying() && !app.GetUIStack()->IsGamePaused());
            CHECK(!app.GetCameraManager()->HasTemporaryView());
            ++completed;
        });
        shot.OnUpdate(.3f);
        CHECK(shot.IsPlaying() && completed == 0);
        shot.OnUpdate(.3f);
        const float afterReturn = first.pausedIdleTime;
        shot.OnUpdate(.3f);
        CHECK(first.pausedIdleTime == afterReturn);
        CHECK(completed == 1 && first.GetForward() == original);

        CHECK(shot.Begin(first, second, {.duration = 0.f}));
        CHECK(Vector3::Dot(first.GetForward(), Vector3::UnitX) > .999f);
        shot.Cancel();
        CHECK(!shot.IsPlaying() && first.GetForward() == original);
        CHECK(shot.Begin(first, second));
        shot.OnUpdate(.1f);
        shot.Return([&] { ++completed; });
    }
    // 復帰途中に片方が破棄されても、生存中の相手とカメラを戻せる。
    shot.Cancel();
    shot.OnUpdate(1.f);
    CHECK(first.GetForward() == original && completed == 1);
    CHECK(!app.GetCameraManager()->HasTemporaryView());
    CHECK(!app.GetUIStack()->ProcessInput(toy::InputState{}));
}

void DialoguePlayback()
{
    toy::Application app;
    toy::VKRenderer renderer;
    app.GetCameraManager()->BindOutput(&renderer);
    app.GetCameraManager()->SetManualView(Matrix4::CreateLookAt(Vector3(0, 2, -8), Vector3::Zero, Vector3::UnitY));
    struct Room : IScene
    {
        using IScene::PrepareStagedDialogue;
        using IScene::SetupStagedDialogue;
        using IScene::SetCutsceneActive;
        using IScene::HoldCutsceneView;
        using IScene::RegisterScenario;
        using IScene::GetEventBus;
    } scene;
    DialogueShot shot(&app);
    Body hero(app), master(app);
    hero.SetPosition(Vector3(-1, 0, 0));
    const DialogueActor first{"Hero", hero.GetTargetHandle()}, second{"Master", master.GetTargetHandle()};
    const auto assets = std::filesystem::path(__FILE__).parent_path().parent_path() / "fixtures/Dialogue";

    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("DialoguePlayback_" + std::to_string(SDL_GetTicksNS()));
    fs::copy(assets, root, fs::copy_options::recursive);
    game_entry::ProjectData::Mount(*app.GetAssetManager(), root);
    scene.Init({&app});
    // 通常の会話用シーンには固定カメラの配役がない。
    CHECK(!scene.PrepareStagedDialogue());
    CHECK(!scene.SetupStagedDialogue({}));
    // 初回の Supports / Play では台本ディレクトリが既になくてもよい。
    fs::remove_all(root);

    // 画面だけを差し替え、実際のシナリオ、カメラと UIStack を進める。
    ScenarioPlayer::Decide decide;
    std::vector<std::string> lines, signals;
    bool fail = false;
    DialogueController::Display display{
        [&](const ScenarioLine& line, ScenarioPlayer::Decide next) {
            lines.push_back(line.text);
            decide = std::move(next);
            if (fail)
            {
                throw std::runtime_error("display failed");
            }
        },
        [&] {
            if (decide)
            {
                decide(0);
            }
        }, // MessageBoxActor::Close も通常行を決定する
        false};
    auto restored = [&] {
        CHECK(!shot.IsPlaying() && !app.GetUIStack()->IsGamePaused());
        CHECK(!app.GetCameraManager()->HasTemporaryView());
    };
    auto& bus = scene.GetEventBus();
    std::vector<Connection> slots;
    for (auto name : {"OniTaiji.GoField","OniTaiji.GoSnow","Test.CodeEnd"})
    {
        bus.Registry().Register({name});
        slots.push_back(bus.ConnectSlot(name, [&](const Event& event) { signals.push_back(event.name); }));
    }
    auto done = [&] { restored(); };
    DialogueController intro(scene, shot, display);
    CHECK(!intro.Play("Missing", first, second, done));
    CHECK(!intro.Play("Intro", first, {"Missing", {}}, done));
    CHECK(!intro.Play("Talk", first, second, done));
    restored();
    CHECK(intro.Play("Intro", first, second, done, {.duration = 1.f}));
    CHECK(!intro.Play("Intro", first, second, done));
    CHECK(app.GetUIStack()->IsGamePaused() && lines.back() == "Start");
    shot.OnUpdate(1.f);
    decide(0);
    decide(0);
    shot.OnUpdate(.5f);
    CHECK(signals.empty() && intro.IsPlaying());
    shot.OnUpdate(.5f);
    bus.Dispatch();
    CHECK(signals.size() == 1 && signals.back() == "OniTaiji.GoField");

    display.choices = true;
    DialogueController field(scene, shot, display);
    CHECK(field.Play("Talk", first, second, done));
    const auto stale = decide;
    const auto count = lines.size();
    field.Cancel();
    restored();
    CHECK(lines.size() == count);
    CHECK(field.Play("Talk", first, second, done));
    stale(0);
    CHECK(lines.back() == "Hello");
    auto advance = decide;
    advance(0);
    advance(0);
    CHECK(lines.back() == "Travel?" && lines.size() == count + 2);
    shot.OnUpdate(1.f);
    decide(1);
    shot.OnUpdate(1.f);
    bus.Dispatch();
    CHECK(signals.size() == 2 && signals.back() == "OniTaiji.GoSnow");

    CHECK(field.Play("Intro", first, second, done));
    shot.OnUpdate(1.f);
    decide(0);
    field.Cancel();
    shot.OnUpdate(1.f);
    restored();
    bus.Dispatch();
    CHECK(signals.size() == 2);
    CHECK(field.Play("Talk", first, second, done));
    advance = decide;
    advance(0);
    CHECK(lines.back() == "Travel?");
    field.Cancel();
    decide(1);
    restored();
    bus.Dispatch();
    CHECK(signals.size() == 2);

    ScenarioDesc code{.eventID = "Intro", .start = "start"};
    code.lines["start"] = {.text = "From C++", .routes={{.emission=EventEmissionDesc{"Test.CodeEnd"}}}};
    auto rejects = [&](const ScenarioDesc& scenario) {
        try { scene.RegisterScenario(scenario); }
        catch (const std::exception&) { return true; }
        return false;
    };
    auto bad = code;
    bad.lines["start"].routes.front().next = "missing";
    CHECK(rejects(bad));
    scene.RegisterScenario(code);
    CHECK(rejects(code));
    CHECK(intro.Supports("Intro"));
    CHECK(field.Play("Intro", first, second, done));
    CHECK(lines.back() == "From C++");
    shot.OnUpdate(1.f);
    decide(0);
    shot.OnUpdate(1.f);
    bus.Dispatch();
    CHECK(signals.size() == 3 && signals.back() == "Test.CodeEnd");
    CHECK(field.Supports("Talk"));
    fail = true;
    CHECK(!field.Play("Intro", first, second, done));
    restored();
    bus.Dispatch();
    CHECK(signals.size() == 3);
    toy::Actor owner(&app);
    auto* fixed = owner.CreateComponent<toy::FixedCameraComponent>();
    auto& cameras = *app.GetCameraManager();
    CHECK(cameras.Activate(fixed->Handle()));
    fixed->SetIsEnabled(false);
    scene.SetCutsceneActive(true);
    scene.SetCutsceneActive(false);
    CHECK(!fixed->GetIsEnabled());
    fixed->SetIsEnabled(true);
    scene.SetCutsceneActive(true);
    CHECK(!fixed->GetIsEnabled());
    const Vector3 eye(3, 4, 5);
    auto held = cameras.BeginTemporaryView(eye, Vector3::Zero, 0.f);
    scene.HoldCutsceneView(held);
    CHECK(!held && !cameras.HasTemporaryView() && (renderer.GetCameraPosition() - eye).Length() < .001f);
    scene.Unload();
    CHECK(fixed->GetIsEnabled());
    scene.Init({&app});
    CHECK(!field.Supports("Talk") && !intro.Supports("Intro"));
    scene.Unload();
}

void StandaloneEffectActor()
{
    toy::Application app;
    LocalLightDesc spot{.name = "Spark", .type = LocalLightType::Spot};
    spot.castShadow = true;
    CHECK(ParseLocalLight(LocalLightJson(spot)) == spot);
    EffectActorDesc fx;
    fx.particle.emplace();
    fx.particle->id = "Fire";
    fx.particle->texture = "Definitions/Textures/Fire.png";
    fx.particle->light = spot;
    fx.light = LocalLightDesc{.enabled = false};
    fx.scale = 1.5f;
    const auto restored = ParseEffectActor(EffectActorJson(fx));
    CHECK(restored.particle == fx.particle && restored.light == fx.light && restored.scale == fx.scale);
    fx.scale = 0;
    bool rejected = false;
    try { fx.Validate(); } catch (const std::invalid_argument&) { rejected = true; }
    CHECK(rejected);

    EffectActorDesc desc;
    desc.scale = 2.5f;
    const Vector3 position(3, 4, 5);
    auto* effect = app.GetActorManager()->Create<EffectActor>(desc, position);
    effect->OnUpdate(0.016f);
    CHECK(effect->GetPosition() == position && effect->GetScale() == desc.scale);
    CHECK(effect->GetState() != toy::Actor::State::Dead);
}
} // namespace

void RunSceneTests()
{
    ItemDesc peach{.id = "Peach", .name = "桃", .description = "果物", .maxStack = 3};
    CHECK(ParseItem(ItemJson(peach)) == peach);
    CHECK(!effect::Definitions().empty());
    for (const auto& definition : effect::Definitions())
    {
        CHECK(!definition.id.empty() && definition.label && *definition.label);
        CHECK(effect::FindDefinition(definition.type) == &definition);
        CHECK(effect::FindDefinition(definition.id) == &definition);
        auto item = peach;
        item.use = ItemUseDesc{true, {definition.Create(), {definition.type, definition.minimum},
                                      {definition.type, definition.maximum}}};
        CHECK(effect::Valid(item.use->effects));
        CHECK(ParseItem(ItemJson(item)) == item);
    }
    for (const auto* effects : {"[]", R"([{"type":"Unknown","amount":1}])",
                                R"([{"type":1,"amount":1}])", R"([{"type":"HealHP","amount":2147483648}])",
                                R"([{"type":"HealMP","amount":-1}])", R"([{"type":"HealHP","amount":0}])", R"([{"type":"HealHP","amount":1.5}])"})
    {
        bool rejected = false;
        try { ParseItem(std::string(R"({"version":1,"id":"P","name":"P","use":{"consume":true,"effects":)") + effects + "}}"); }
        catch (const std::invalid_argument&) { rejected = true; }
        CHECK(rejected);
    }
    Inventory bag(ItemCatalog({peach, {.id = "Tea", .name = "茶", .sortOrder = -1}}));
    CHECK(!bag.Add("Missing") && !bag.Add("Peach", 0) && !bag.Has("Peach", -1));
    CHECK(bag.Add("Peach", 2) && bag.Add("Tea") && bag.Items().front().itemId == "Tea");
    CHECK(!bag.Add("Peach", 2147483647) && !bag.Remove("Peach", 3));
    CHECK(bag.Count("Peach") == 2 && bag.Add("Peach") && !bag.CanAdd("Peach"));
    CHECK(bag.Remove("Peach", 3) && !bag.Has("Peach") && bag.Items().size() == 1);
    bag.Clear();
    CHECK(bag.Items().empty());
    PrimitiveObjects();
    GameApplicationLifecycle();
    LayoutRotations();
    SceneDefinitionResolution();
    CodeLayout();
    FlowFiles();
    SceneFlowLifecycle();
    SimultaneousEvents(false);
    SimultaneousEvents(true);
    ProgressEvents();
    InteractionSelection();
    PhaseNPCs(false);
    PhaseNPCs(true);
    ManagedPlayer();
    SceneActorLifetime();
    DirectionLifecycle();
    QuestLifecycle();
    SaveLifecycle();
    EncounterLifecycle();
    PartyLifecycle();
    CutsceneLifecycle();
    DialogueShotLifecycle();
    DialoguePlayback();
    StandaloneEffectActor();
}
} // namespace tests
