#include "GameplaySmoke.h"
#include "CharacterRendering.h"
#include "KitCore/Application/Audio.h"
#include "KitUI/Widgets/DetailListActor.h"
#include "KitWorld/Object/ObjectJson.h"
#include "KitWorld/Object/StaticObject.h"
#include "KitWorld/Light/LocalLightRuntime.h"
#include "Engine/Core/Application.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "KitWorld/Particle/ParticleRuntime.h"
#include "KitWorld/Particle/ParticleJson.h"
#include "KitUI/HUD/HudJson.h"
#include "../../Game/ProjectData.h"
#include <fstream>
#include "Graphics/Mesh/UnlitMeshComponent.h"
#include "FieldSmoke.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Light/SpotLightComponent.h"
#include "KitCore/Project/ProjectPaths.h"
#include "Graphics/Billboard/TextBillboardComponent.h"
#include "Graphics/Sprite/GroundConformSpriteComponent.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "Environment/WeatherOverlayComponent.h"
#include "Environment/EnvironmentSystem.h"
// ビルド先で実行し、OniTaiji の実際の Player と Designer の両方を検証する。
#include "TestSupport.h"
#include "ToyKit.h"
#include "KitWorld/Capture/SceneCaptureRuntime.h"
#include "Graphics/Effect/RenderSurfaceComponent.h"
#include "KitScene/CastActor.h"
#include "KitScene/Audio/SceneAudio.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitGameplay/Spawn/Spawner.h"
#include <cstdlib>
#include <limits>
#include "KitWorld/Object/ObjectRuntime.h"
#include "Asset/Geometry/VertexArray.h"
#include "Physics/PhysWorld.h"
#include "Render/LightingManager.h"
#include "Render/RenderQueue.h"
#include <cstring>
#include "ToyLib.h"
#include "Render/RenderBackendState.h"
#include "../../ToyLib/src/Render/FrameQueueBuilder.h"
#include "../../ToyKitGear/src/GearEditor/Layout/StagePanel.h"
#include <imgui.h>
#include "Physics/BoundingVolumeComponent.h"
#include <iostream>
#include <filesystem>

namespace {
using namespace toy::kit;

// 取得物・別の配置物の購読・フェーズ進行を同じ Scene キューで検証する。
void CheckPhasedPickup(toy::Application& app)
{
    struct Pickup : IScene
    {
        using IScene::ProcessPlayerInput;
        using IScene::CurrentInteraction;
        int reactions = 0;
        void DefineWorld() override
        {
            StaticObjectDesc brick;
            brick.model = "Definitions/Objects/brick.glb";
            RegisterStaticObject("Gate", brick);
            brick.interaction = InteractionSpec{false, 3.f, "拾う", false, Events::Item::Collected, "Brick"};
            RegisterStaticObject("Brick", brick);
            SceneLayoutDesc layout;
            layout.player.emplace().type = "Momotaro";
            layout.staticObjects = {{.type="Brick", .targetId="Brick1"},
                                    {.type="Gate", .position=Vector3(4,0,0), .targetId="Gate1"}};
            SetLayout(std::move(layout));
            PhaseDesc phases;
            phases.initial = "Collect";
            phases.phases["Collect"].weather = toy::WeatherType::STORM;
            phases.phases["Collect"].weatherFadeSec = 5.f;
            phases.phases["Done"].weatherFadeSec = 10.f;
            phases.phases["Collect"].interactions["Brick"] = true;
            phases.phases["Collect"].transitions.push_back({"Done", {"Item.Collected", {{"itemId", "Brick"}}}});
            phases.phases["Done"].interactions["Brick"] = true;
            SetPhases(std::move(phases));
        }

        void SpawnCharacters() override
        {
            CHECK(SpawnLayoutPlayer("Momotaro", {}));
            const auto* gate = FindPreviewTarget(GetSceneLayoutDesc()->staticObjects[1].position);
            CHECK(gate && gate->prefab.Resolve());
            auto* door = dynamic_cast<StaticObject*>(gate->prefab.Resolve());
            CHECK(door);
            door->ConnectSceneSlot(GetEventBus(), {{"Item.Collected"}, {SourceKind::Placement, "Brick1"}}, [this, door](const Event&) {
                ++reactions;
                door->SetVisible(false);
                door->SetCollisionEnabled(false);
            });
        }
    } scene;
    auto bag = std::make_shared<Inventory>(ItemCatalog({{.id="Brick", .name="Brick", .maxStack=1}}));
    scene.BindInventory(bag);
    scene.Init({&app});
    const auto* environment = app.GetEnvironmentSystem();
    CHECK(environment->State().dome.lightning == .8f);
    CHECK(bag->Add("Brick"));
    scene.ProcessPlayerInput({}, true);
    scene.Tick(0.f);
    CHECK(scene.reactions == 0 && scene.CurrentInteraction() && bag->Remove("Brick"));
    CHECK(scene.Phases().Current() == "Collect" && scene.CurrentInteraction());
    scene.ProcessPlayerInput({}, true);
    scene.Tick(0.f);
    CHECK(scene.Phases().Current() == "Done" && scene.reactions == 1 && bag->Count("Brick") == 1);
    // 標準天候に戻る最初のフレームでは、目標だけが変わる。
    CHECK(environment->Settings().weather.type == toy::WeatherType::CLEAR);
    CHECK(environment->State().dome.lightning == .8f);
    const auto& item = scene.GetSceneLayoutDesc()->staticObjects.front();
    scene.StaticObjects().at(item.type)(item);
    scene.ProcessPlayerInput({}, true);
    scene.Tick(0.f);
    CHECK(!scene.CurrentInteraction() && !scene.FindPreviewTarget(item.position) && scene.reactions == 1);
    scene.Unload();
    app.GetActorManager()->Finalize();
}

struct Room : IScene
{
    using IScene::SetHudLayout;
    using IScene::GetEventBus;
    int arrivals = 0;
    void ConfigureRuntime(runtime::CharacterRegistry& registry) override
    {
        auto& definitions = GetEventBus().Registry();
        if (!definitions.Find("Test.Ready")) definitions.Register(
            {"Test.Ready", "Ready", EventScope::Scene, {{"count", EventFieldType::Integer},
             {"ratio", EventFieldType::Number}, {"active", EventFieldType::Boolean}, {"id", EventFieldType::String}}});
        if (!definitions.Find("Test.Other")) definitions.Register({"Test.Other"});
        // NPC の初回 Enter は生成関数がシーンに個体を返す前に走る。
        registry.behaviors.at("ToyKit.Preset.PatrolOrWatch").draftSource =
            "return {onEnter=function(self,ctx) ctx:request('ToyKit.Idle'); "
            "ctx:emitSignal('Test.Ready',nil,{count=3,ratio=0.5,active=true,id='Master'}); ctx:emitSignal('Test.Other') end}";
    }

    ResourcePool mp{20};
    int reads = 0;
    float ratio = .25f;
    HudGauge* gauge = nullptr;
    Character* hero = nullptr;
    using IScene::Dialogue;
    using IScene::PlayerRuntime;
    using IScene::ProcessPlayerInput;
    int activations = 0;
    int collected = 0;
    PlacementDesc peach{.type = "Object/Peach", .targetId = "Peach1"};
    void CheckCollect()
    {
        BindInventory(std::make_shared<Inventory>(ItemCatalog({{.id="Peach", .name="桃"}})));
        const int before = collected;
        ObjectAsset asset;
        asset.desc.id = "Peach";
        asset.desc.primitive = PrimitiveDesc{primitive::Sphere{.1f}};
        asset.desc.wall = true;
        asset.desc.interaction = InteractionSpec{true, 2.f, "拾う", false, Events::Item::Collected, "Peach"};
        peach.position = hero->GetPosition();
        PlaceStaticObject(asset, peach);
        auto* preview = FindPreviewTarget(peach.position);
        CHECK(preview && preview->actor.Resolve());
        auto* body = preview->prefab.Resolve();
        CHECK(body && body->GetBodyCollider() && body->GetBodyCollider()->GetEnabled());
        const auto handle = body->GetTargetHandle();
        auto* mesh = preview->actor.Resolve()->GetComponent<toy::MeshComponent>();
        CHECK(mesh && mesh->IsVisible());
        bool hidden = false;
        body->OnDespawned().Connect([&](const LifecycleEvent&) {
            hidden = !body->GetBodyCollider() && !body->IsActive() && !mesh->IsVisible();
        });
        Tick(0.f);
        CHECK(CurrentInteraction() && CurrentInteraction()->prompt.ends_with("拾う"));
        ProcessPlayerInput({}, true);
        ProcessPlayerInput({}, true);
        CHECK(!handle.Resolve());
        CHECK(hidden);
        CHECK(!CurrentInteraction() && collected == before);
        Tick(0.f);
        CHECK(collected == before + 1 && !Dialogue()->IsPlaying());
        PlaceStaticObject(asset, peach);
        CHECK(CurrentInteraction() && CurrentInteraction()->prompt.ends_with("話しかける"));
    }
    using IScene::CurrentInteraction;
    using IScene::UseFixedCamera;

    void SpawnCharacters() override
    {
        CHECK(NPCs().contains("Master") && !SpawnLayoutPlayer("Master"));
        hero = SpawnLayoutPlayer("Momotaro", {
            .requiresCombat = true,
            .fallbackPlacement = {Vector3(1, 0, 0), Quaternion(Vector3::UnitY, Math::ToRadians(180.f)), 1.25f}});
        CHECK(hero && hero->GetPosition() == Vector3(1, 0, 0));
        CHECK(hero->GetScale() == 1.25f);
        CHECK(Vector3::Transform(Vector3::UnitZ, hero->GetRotation()).z < -.99f);
        CHECK(hero && !SpawnLayoutPlayer("Momotaro"));
        OnNPCSpawned("Master", [this](Prefab& npc) {
            BindInteraction(npc, "Master", {true, 4.f, "話しかける"});
        });
        ConnectSlot("Item.Collected", [this](const Event& event) {
            if (std::get<std::string>(event.payload.at("itemId")) == "PauseProbe") return;
            CHECK(event.source.definitionId == "Object/Peach" && event.source.placementId == "Peach1" && event.source.instanceId != 0);
            CHECK(std::get<std::string>(event.payload.at("itemId")) == "Peach");
            CHECK(std::get<std::string>(event.payload.at("collectorId")) == "Momotaro");
            ++collected;
        });
        ConnectSlot("Interaction.Activated", [this](const Event& event) {
            CHECK(event.source.definitionId == "Master" && event.source.instanceId != 0);
            CHECK(std::get<std::string>(event.payload.at("placementId")) == "Master");
            ++activations;
        });
        // Layout ファイルを持たないテストシーンで、通常の配置と同じ生成関数を呼ぶ。
        NPCs().at("Master")({.type = "Master", .position = Vector3(2, 0, 0), .targetId = "Master"});
        // 生成後に接続しても初回の配送に間に合う。再 Init で二重接続しない。
        ConnectSlot("Test.Ready", [this](const Event& event) {
            CHECK(event.name == "Test.Ready" && event.source.placementId == "Master" && event.source.definitionId == "Master" && event.source.state == "Roam");
            CHECK(std::get<std::int64_t>(event.payload.at("count")) == 3);
            CHECK(std::get<double>(event.payload.at("ratio")) == 0.5);
            CHECK(std::get<bool>(event.payload.at("active")));
            CHECK(std::get<std::string>(event.payload.at("id")) == "Master");
            ++arrivals;
        });
    }

    void DefineUI() override
    {
        auto font = GetApp()->GetAssetManager()->GetFont(toy::Mount::ToyKit, "Font/rounded-mplus-1c-bold.ttf", 18);
        CHECK(font && font->IsValid());
        gauge = CreateActor<toy::Actor>()->CreateComponent<HudGauge>(Hud(), "MP", HudGaugeDesc{
            .fallback = {Vector2(20, 20), Vector2(316, 26)}, .font = font, .label = "MP"});
        SetHudLayout({"Room", StandardHud::Slots()});
        RegisterScenarioSlot({"Master", "MasterTalk", "Momotaro"});
    }

    void Update(float) override { gauge->SetValue(static_cast<int>(mp.Value()), static_cast<int>(mp.Max())); }
};

void CheckSoftShadow(toy::Actor& owner, std::string_view caption)
{
    for (auto* text : owner.GetAllComponents<toy::TextSpriteComponent>())
    {
        if (text->GetText() != caption)
        {
            continue;
        }
        toy::RenderQueue queue;
        text->GatherRenderItems(queue);
        CHECK(queue.Items().size() == 2);
        const auto& shadow = queue.Items().front();
        const auto& face = queue.Items().back();
        const auto& tint = queue.GetSpritePayload(shadow.payloadIndex);
        CHECK(tint.tint == Vector3::Zero);
        CHECK(tint.opacity == queue.GetSpritePayload(face.payloadIndex).opacity * .45f);
        const auto delta = shadow.world.GetTranslation() - face.world.GetTranslation();
        const float scale = owner.GetApp()->GetRenderer()->GetUIScaleInfo().scale;
        CHECK(std::abs(delta.x - scale) < .001f && std::abs(delta.y + scale) < .001f);
        return;
    }
    throw std::runtime_error("Missing UI text: " + std::string(caption));
}

void CheckStudioHud(Room& room)
{
    auto& hud = room.Hud();
    const auto original = hud.Layout();
    HudLayoutDesc invalid{"Room", StandardHud::Slots()};
    invalid.nameBoards.styles["Missing"].font = "Font/DoesNotExist.ttf";
    invalid.nameBoards.defaultStyle = "Missing";
    invalid.nameBoards.distance = {42, 5};
    room.SetHudLayout(invalid);
    CHECK(!room.ReloadDefinitions(SceneReloadScope::Hud));
    CHECK(hud.Layout() == original && room.GetActorHud().Distance().maxDistance == 0);
    room.SetHudLayout({"Room", StandardHud::Slots()});
    const toy::UIRect root{Vector2::Zero, Vector2(1280,720)};
    // 枠だけの Text と標準部品を、直接指定と保存後の両方で生成する。
    HudLayoutDesc simple{"Minimal", {
        {.id = "Frame", .type = HudSlotType::Text, .layout = {.size = Vector2(200, 30)}},
        {.id = "Value", .type = HudSlotType::Text, .layout = {.size = Vector2(200, 30)}, .widget = HudWidgetStyle{}}
    }};
    for (const auto& input : {simple, ParseHudLayout(HudLayoutJson(simple))})
    {
        hud.SetLayout(input, root);
        CHECK(!hud.Text("Frame") && hud.Text("Value"));
        CHECK(hud.Text("Value")->GetFont()->GetPointSize() == HudWidgetStyle{}.fontSize);
        hud.SetLayout({}, root);
    }
    auto layout = ParseHudLayout(R"({
        "version":1, "id":"Test", "slots":[
            {"id":"Bar","type":"Panel","widget":{"alpha":0.5},"layout":{"offset":[10,20],"size":[600,80]},
             "children":[
                {"id":"Info","type":"Text","widget":{"text":"Ready","fontSize":20},"layout":{"offset":[5,6],"size":[180,32]}},
                {"id":"Energy","type":"Gauge","widget":{},"label":"MP","layout":{"size":[300,26]}}
             ]},
            {"id":"MP","type":"Gauge","widget":{},"layout":{"size":[200,26]}}
        ]})");
    hud.SetLayout(layout, root);
    CHECK(hud.Panel("Bar") && hud.Panel("Bar")->GetAlpha() == .5f);
    CHECK(!hud.Text("Bar") && !hud.Gauge("MP") && room.gauge->Ratio() == .5f);
    auto* text = hud.Text("Info");
    auto* energy = hud.Gauge("Energy");
    CHECK(text && energy && text->GetText() == "Ready" && text->GetFont()->GetPointSize() == 20);
    CHECK(text->GetOffset() == Vector3(15,26,0));
    Cooldown timer;
    for (float duration : {2.5f, 7.f})
    {
        timer.Start(duration);
        timer.Update(duration / 2);
        energy->SetRatio(timer.Progress());
        CHECK(energy->Ratio() == .5f);
        timer.Update(duration / 2);
        energy->SetRatio(timer.Progress());
        CHECK(energy->Ratio() == 1.f && timer.IsReady());
    }
    energy->SetValue(1, 4);
    CheckSoftShadow(*energy->GetOwner(), "MP");
    CheckSoftShadow(*energy->GetOwner(), "1/4");
    auto& info = layout.slots.front().children.front();
    // プレビューで同じ部品を使いながら影を追加・解除できる。
    toy::RenderQueue textQueue;
    text->GatherRenderItems(textQueue);
    CHECK(textQueue.Items().size() == 1);
    info.widget->shadow = {.enabled = true, .opacity = 0.4f, .offset = Vector2(-3, 1)};
    hud.SetLayout(layout, root);
    textQueue.Clear();
    text->GatherRenderItems(textQueue);
    CHECK(textQueue.Items().size() == 2);
    CHECK(textQueue.GetSpritePayload(textQueue.Items().front().payloadIndex).opacity == 0.4f);
    CHECK(textQueue.Items().front().world.GetTranslation().x < textQueue.Items().back().world.GetTranslation().x);
    info.widget->shadow.enabled = false;
    hud.SetLayout(layout, root);
    textQueue.Clear();
    text->GatherRenderItems(textQueue);
    CHECK(textQueue.Items().size() == 1);
    info.layout.offset.x = 12;
    info.widget->text = "Start";
    info.widget->fontSize = 24;
    info.widget->color = Vector3(1,0,0);
    hud.SetLayout(layout, root);
    CHECK(hud.Text("Info") == text && text->GetOffset().x == 22);
    CHECK(text->GetText() == "Start" && text->GetColor() == Vector3(1,0,0));
    CHECK(text->GetFont()->GetPointSize() == 24 && energy->Ratio() == .25f);
    info.widget->text.reset();
    hud.SetLayout(layout, root);
    CHECK(text->GetText().empty());
    text->SetText("runtime");
    hud.SetLayout(layout, root);
    CHECK(text->GetText() == "runtime");
    info.type = HudSlotType::Panel;
    info.widget.emplace();
    hud.SetLayout(layout, root);
    CHECK(!hud.Text("Info") && hud.Panel("Info"));
    // 型違い・削除中の値は評価せず、復元時は現在の値と色を使う。
    hud.BindText("Info", [&room] { return std::to_string(++room.reads); });
    hud.BindGauge("Energy", [&room] { return room.ratio; });
    hud.UpdateValues();
    CHECK(room.reads == 0 && energy->Ratio() == .25f);
    info.type = HudSlotType::Text;
    info.widget->color = Vector3(0,1,0);
    hud.SetLayout(layout, root);
    CHECK(hud.Text("Info")->GetText() == "1");
    room.ratio = .75f;
    room.Tick(0.f);
    CHECK(hud.Text("Info")->GetText() == "2" && energy->Ratio() == .75f);
    hud.SetLayout({}, root);
    hud.UpdateValues();
    CHECK(room.reads == 2);
    hud.BindText("Info", [](auto& label, const Vector3& normal) {
        label.SetText("Restored");
        CHECK(normal == Vector3(0,1,0));
    });
    hud.SetLayout(layout, root);
    CHECK(hud.Text("Info")->GetText() == "Restored" && hud.Gauge("Energy")->Ratio() == .75f);
    hud.SetLayout({}, root);
    CHECK(!hud.Panel("Info") && !hud.Gauge("Energy"));

    auto& actors = room.GetActorHud();
    std::optional<CharacterStatus> bossStatus = CharacterStatus{30, 60, false, true};
    const auto boss = actors.BindHealth("BossHP", [&bossStatus]
    {
        return bossStatus;
    }, {});
    hud.BindGauge("PlayerHP", [](HudGauge& gauge, const Vector3& normal) {
        CHECK(normal == Vector3(.25f,.85f,.35f));
        gauge.SetValue(30, 100);
    });
    for (const auto* scene : {"Field", "Snow"})
    {
        hud.SetLayout(LoadSceneHud(game_entry::ProjectData("Game/OniTaiji"), scene), root);
        CHECK(hud.Panel("PlayerStatus") && hud.Panel("PlayerStatus")->GetAlpha() == .6f);
        CHECK(hud.Gauge("PlayerHP") && hud.Gauge("PlayerHP")->Ratio() == .3f);
        CHECK(hud.Gauge("PlayerMP") && hud.Gauge("MagicCooldown"));
        CHECK(hud.Gauge("BossHP")->IsVisible() && hud.Gauge("BossHP")->Ratio() == .5f);
        bossStatus.reset();
        hud.UpdateValues();
        hud.UpdateVisibility();
        CHECK(!hud.Gauge("BossHP")->IsVisible());
        bossStatus = CharacterStatus{15, 60, false, true};
        hud.UpdateValues();
        hud.UpdateVisibility();
        CHECK(hud.Gauge("BossHP")->IsVisible() && hud.Gauge("BossHP")->Ratio() == .25f);
        bossStatus->hp = 30;
        actors.SetNameBoardsVisible(false);
        hud.UpdateVisibility();
        CHECK(hud.Gauge("BossHP")->IsVisible());
        actors.SetNameBoardsVisible(true);
        actors.SetAllVisible(false);
        hud.UpdateVisibility();
        CHECK(!hud.Gauge("BossHP")->IsVisible());
        actors.SetAllVisible(true);
    }
    hud.ShowGaugeWhen("BossHP", [] { return true; });
    actors.SetVisible(boss, false);
    hud.UpdateVisibility();
    CHECK(!hud.Gauge("BossHP")->IsVisible());
    actors.SetVisible(boss, true);
    hud.ShowGaugeWhen("BossHP", [] { return false; });
    hud.UpdateVisibility();
    CHECK(!hud.Gauge("BossHP")->IsVisible());
    hud.ShowGaugeWhen("BossHP", {});
    const auto replacement = hud.BindGauge("BossHP", [] { return .25f; });
    actors.Remove(boss);
    hud.UpdateValues();
    hud.UpdateVisibility();
    CHECK(hud.Gauge("BossHP")->IsVisible() && hud.Gauge("BossHP")->Ratio() == .25f);
    CHECK(hud.UnbindGauge("BossHP", replacement));
    hud.UpdateValues();
    hud.UpdateVisibility();
    CHECK(!hud.Gauge("BossHP")->IsVisible());
    hud.BindGauge("BossHP", [] { return .75f; });
    CHECK(!hud.UnbindGauge("BossHP", replacement));
    hud.UpdateValues();
    hud.UpdateVisibility();
    CHECK(hud.Gauge("BossHP")->IsVisible() && hud.Gauge("BossHP")->Ratio() == .75f);
}

void CheckMenus(toy::Application& app)
{
    struct Run : IScene { using IScene::ShowResult; };
    GameFlow flow(&app);
    Run* run = nullptr;
    int visits = 0;
    CHECK(flow.RegisterScene("Run", [&] {
        auto scene = std::make_unique<Run>();
        run = scene.get();
        ++visits;
        return scene;
    }));
    CHECK(flow.RegisterScene<IScene>("Title"));
    flow.EnablePauseMenu({.restart = true, .titleScene = "Title"});
    CHECK(flow.SetInitialScene("Run"));
    flow.Update(2.f);
    GroundDesc plane;
    plane.position = Vector3(5, -2, 3);
    plane.planeSize = 20;
    CHECK(!run->GetStage().PlaceGround(plane, {}));
    GroundDesc sea = plane;
    plane.autoPlayArea = true;
    auto area = run->GetStage().PlaceGround(plane, {});
    CHECK(area && area->min == Vector3(-4,0,-6) && area->max == Vector3(14,0,12));
    toy::GroundHit hit;
    CHECK(app.GetPhysWorld()->Terrain().HighestAt(Vector3(6,5,3), hit) && hit.y == -2);
    CHECK(!app.GetPhysWorld()->Terrain().HighestAt(Vector3(16,5,3), hit));
    CHECK(app.GetPhysWorld()->Terrain().HighestAt(Vector3(14.5f,5,3), hit));
    sea.ocean = true;
    CHECK(!run->GetStage().PlaceGround(sea, {}));
    CHECK(!app.GetPhysWorld()->Terrain().HighestAt(Vector3(6,5,3), hit));
    sea.collision = true;
    CHECK(!run->GetStage().PlaceGround(sea, {}));
    CHECK(app.GetPhysWorld()->Terrain().HighestAt(Vector3(6,5,3), hit) && hit.y == -2);
    sea.collision = false;
    sea.autoPlayArea = true;
    area = run->GetStage().PlaceGround(sea, {});
    CHECK(area && area->min == Vector3(-4,0,-6) && area->max == Vector3(14,0,12));
    CHECK(!app.GetPhysWorld()->Terrain().HighestAt(Vector3(6,5,3), hit));
    plane.planeSize = 1;
    area = run->GetStage().PlaceGround(plane, {});
    CHECK(area && area->Valid() && std::abs(area->max.x - area->min.x - .8f) < .0001f);
    auto* ui = app.GetUIStack();
    auto top = [&] { return dynamic_cast<toy::ChoiceListActor*>(ui->GetTop()); };
    std::vector<std::string> events;
    std::vector<MenuEntry> bag;
    auto handle = [&](const std::string& id, const std::string& event) {
        events.push_back(id + "/" + event);
        if (event == "bag") CHECK(run->OpenMenu("bag"));
    };
    MenuDesc mainMenu{.id = "main", .title = "Menu", .pauseGame = true,
                      .items = {{"Exit", "exit"}, {"Bag", "bag", false}}};
    CHECK(!run->RegisterMenu({}, handle));
    CHECK(!run->RegisterMenu(mainMenu, {}));
    CHECK(!run->RegisterMenuProvider("bag", {}));
    CHECK(run->RegisterMenu(mainMenu, handle));
    CHECK(!run->RegisterMenu(mainMenu, handle));
    CHECK(run->RegisterMenu({.id = "bag", .dynamic = DynamicMenuDesc{"BagRows", MenuLayout::ChoiceList}}));
    CHECK(!run->OpenMenu("bag"));
    CHECK(run->RegisterMenuProvider("BagRows", [&] { return MenuContent{"MP 25", bag}; }, [&](const auto& menu, const auto& key) {
        handle(menu, key);
        return std::string{};
    }));
    CHECK(!run->RegisterMenuProvider("BagRows", [&] { return MenuContent{"MP 25", bag}; }));
    CHECK(!run->OpenMenu("unknown") && run->OpenMenu("bag"));
    CHECK(run->CloseMenu("bag"));
    bag = {{"use", "Potion"}};
    CHECK(run->OpenMenu("bag") && !ui->IsGamePaused() && ui->HasActiveModal());
    CHECK(!flow.TogglePauseMenu() && !run->OpenMenu("bag"));
    top()->Cancel();
    CHECK(events.empty() && !run->IsMenuOpen("bag"));
    bag.push_back({"key", "Key"});
    CHECK(run->OpenMenu("main") && ui->IsGamePaused());
    auto* parent = top();
    CheckSoftShadow(*parent, "Exit");
    CheckSoftShadow(*parent, "Bag");
    parent->SetSelectedIndex(1);
    parent->Decide();
    CHECK(events.size() == 1 && events.back() == "main/bag");
    CHECK(top() != parent && top()->GetItemCount() == 2 && ui->IsGamePaused());
    CHECK(!run->CloseMenu("main"));
    top()->Decide();
    CHECK(events.size() == 2 && events.back() == "bag/use");
    CHECK(top() == parent && parent->GetSelectedIndex() == 1);
    CHECK(run->CloseMenu("main") && !ui->IsGamePaused());
    CHECK(run->RegisterMenu({.id = "forced", .allowCancel = false, .items = {{"OK", "ok"}}}, handle));
    CHECK(run->OpenMenu("forced"));
    top()->Cancel();
    CHECK(run->IsMenuOpen("forced") && run->CloseMenu("forced"));
    CHECK(events.size() == 2);
    CHECK(flow.TogglePauseMenu() && ui->IsGamePaused());
    CHECK(ui->IsEnvironmentPaused());
    CHECK(top() && top()->GetItemCount() == 3);
    top()->Cancel();
    CHECK(!ui->IsGamePaused());
    PauseMenuDesc preset;
    preset.items = {{"Bag", "bag", false}};
    CHECK(!flow.EnablePauseMenu(preset));
    CHECK(flow.EnablePauseMenu(preset, handle) && flow.TogglePauseMenu());
    top()->SetSelectedIndex(1);
    top()->Decide();
    CHECK(events.size() == 3 && events.back() == "pause/bag");
    CHECK(!flow.TogglePauseMenu() && run->IsMenuOpen("bag"));
    top()->Cancel();
    CHECK(top()->GetSelectedIndex() == 1 && flow.TogglePauseMenu());
    CHECK(!ui->IsGamePaused());
    CHECK(run->RegisterMenu({.id = "leaf", .items = {
        {.label = "Done", .action = MenuActionType::CloseAll}}}, handle));
    CHECK(run->RegisterMenu({.id = "branch", .pauseGame = true, .items = {
        {"Next", "leaf", true, MenuActionType::OpenMenu}}}, handle));
    CHECK(run->OpenMenu("branch"));
    top()->Decide();
    CHECK(run->IsMenuOpen("branch") && run->IsMenuOpen("leaf") && ui->IsGamePaused());
    top()->Decide();
    CHECK(!run->IsMenuOpen("branch") && !run->IsMenuOpen("leaf") && !ui->IsGamePaused());
    CHECK(events.size() == 3);
    CHECK(run->RegisterMenu({.id = "details", .title = "Details", .width = 520,
                             .dynamic = DynamicMenuDesc{.provider = "BagRows", .visibleRows = 2}}));
    bag.push_back({"third", "Third", "3", "Inspect this entry", {}, false});
    CHECK(run->OpenMenu("details"));
    auto* details = dynamic_cast<DetailListActor*>(ui->GetTop());
    CHECK(details && details->Entries().size() == 3 && !ui->IsGamePaused());
    auto press = [&](toy::Button button) {
        ui->ProcessInput(toy::InputState::FromPressed({button}));
        ui->ProcessInput({});
    };
    press(toy::Button::DPadUp);
    CHECK(details->SelectedIndex() == 2 && details->FirstRow() == 1);
    press(toy::Button::Confirm);
    CHECK(details->IsOpen() && events.size() == 3);
    auto reordered = bag;
    std::swap(reordered.front(), reordered.back());
    details->Reload({"MP 0", reordered}, "updated");
    CHECK(details->Status() == "MP 0");
    CHECK(details->SelectedIndex() == 0 && details->FirstRow() == 0 && details->Feedback() == "updated");
    details->Reload({"MP 25", bag}, {});
    CHECK(details->SelectedIndex() == 2 && details->FirstRow() == 1);
    press(toy::Button::DPadDown);
    CHECK(details->SelectedIndex() == 0 && details->FirstRow() == 0);
    press(toy::Button::Confirm);
    CHECK(!details->IsOpen() && events.size() == 4 && events.back() == "details/use");
    bag.clear();
    CHECK(run->OpenMenu("details") && details->Entries().empty());
    press(toy::Button::Cancel);
    CHECK(!details->IsOpen());
    CHECK(!run->ShowResult({.retry = false}) && !run->ShowResult({.titleScene = "Unknown"}));
    CHECK(run->ShowResult({.title = "CLEAR!", .titleScene = "Title"}));
    CHECK(!run->ShowResult() && !flow.TogglePauseMenu());
    CHECK(top() && top()->GetItemCount() == 2 && top()->GetLayout().size.y == 132.f);
    top()->Cancel();
    CHECK(ui->IsGamePaused());
    top()->Decide();
    CHECK(visits == 2 && !ui->IsGamePaused());
    for (int i = 0; i < 5; ++i)
    {
        flow.Update(2.f);
    }
    CHECK(!run->OpenMenu("main"));
    CHECK(run->RegisterMenu(mainMenu, handle) && run->OpenMenu("main"));
    CHECK(flow.RequestRestart());
    flow.Update(2.f);
    CHECK(!ui->IsGamePaused() && !run->IsMenuOpen("main"));
    for (int i = 0; i < 4; ++i) flow.Update(2.f);
    CHECK(visits == 3 && !run->OpenMenu("main"));
    CHECK(run->ShowResult({.retry = false, .titleScene = "Title"}));
    CHECK(top() && top()->GetItemCount() == 1);
    top()->Decide();
    for (int i = 0; i < 5; ++i)
    {
        flow.Update(2.f);
    }
    CHECK(visits == 3 && !ui->IsGamePaused());
    flow.Shutdown();
    app.GetActorManager()->Finalize();
}

void CheckOcean(toy::Application& app)
{
    toy::Actor owner(&app);
    auto* ocean = owner.CreateComponent<toy::OceanComponent>();
    CHECK(ocean->GetFollowCamera() && ocean->GetGroundPolygons().empty());
    ocean->SetFollowCamera(false);
    ocean->SetHeight(-7.f);
    ocean->SetWindDirection(Vector2(0, 3));
    ocean->SetWaveSpeed(.5f);
    ocean->SetFogEnabled(false);
    ocean->OnUpdate(2.f);
    toy::RenderQueue queue;
    ocean->GatherRenderItems(queue);
    CHECK(queue.Items().size() == 1);
    const auto& item = queue.Items().front();
    CHECK(item.type == toy::RenderItemType::Ocean && item.depthWrite && item.depthTest);
    CHECK(item.world.GetTranslation().y == -7.f);
    const auto& payload = queue.GetOceanPayload(item.payloadIndex);
    CHECK(payload.time == 1.f && payload.wind.y == 1.f && payload.fog == 0.f);
    const auto mesh = ocean->GetGroundPolygons();
    CHECK(mesh.size() == 2 && mesh.front().a.y == -7.f);
    queue.Clear();
    CHECK(queue.PushOceanPayload({}) == 0);
}

void CheckOceanPanel(IScene& field, toy::Application& app)
{
    const auto& scene = *field.GetSceneLayoutDesc();
    CHECK(field.Editing().Layout());
    toy::kit::gear::LayoutDraft draft(*field.Editing().Layout(), &scene);
    const auto it = std::find_if(scene.grounds.begin(), scene.grounds.end(),
                                 [](const auto& ground) { return ground.ocean; });
    CHECK(it != scene.grounds.end());
    const auto* target = field.FindPreviewTarget(it->position);
    CHECK(target && target->actor.Resolve());
    auto* ocean = target->actor.Resolve()->GetComponent<toy::OceanComponent>();
    CHECK(ocean && ocean->HasHeightMap());
    CHECK(field.GetStage().FindOcean(*it) == ocean);
    auto sample = [&] {
        toy::RenderQueue queue;
        ocean->GatherRenderItems(queue);
        return queue.GetOceanPayload(queue.Items().front().payloadIndex);
    };
    const auto original = sample();
    CHECK(original.mapExtent.x > 0 && original.depthRange > 0 && original.foamStrength > 0);
    auto& entry = draft.desc.grounds[it - scene.grounds.begin()];
    auto& settings = entry.oceanSettings;
    settings.shore.foamSpeed = 2;
    settings.shore.foamWidth = .73f;
    settings.shore.depthRange = 5;
    settings.waveStrength = .37f;
    settings.waveSpeed = 2;
    settings.windAngle = 90;
    settings.reflectionStrength = .35f;
    settings.waveScale = 1.5f;
    settings.sunGlitterStrength = 2;
    auto* previous = ImGui::GetCurrentContext();
    auto* context = ImGui::CreateContext();
    ImGui::SetCurrentContext(context);
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {600, 1100};
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.DeltaTime = .125f;
    toy::kit::gear::StagePanel panel;
    game_entry::ProjectData paths(ProjectPaths::Base(*app.GetAssetManager()).string());
    ImGui::NewFrame();
    ImGui::SetNextWindowSize({580, 1000});
    ImGui::Begin("Stage");
    CHECK(!panel.Draw(draft, paths, field, *app.GetAssetManager()));
    ImGui::End();
    ImGui::Render();
    ImGui::DestroyContext(context);
    ImGui::SetCurrentContext(previous);
    const auto preview = sample();
    CHECK(preview.foamTime == original.foamTime + .25f && preview.foamWidth == .73f);
    CHECK(preview.depthRange == 5);
    CHECK(preview.waveStrength == .37f && preview.waveScale == 1.5f && preview.reflection == .35f);
    CHECK(preview.glitter == 2 && preview.time == original.time + .25f && preview.wind.y > .999f);
    panel.Restore(field, scene);
    const auto restored = sample();
    CHECK(restored.foamTime == original.foamTime && restored.depthRange == original.depthRange);
    CHECK(restored.time == original.time && restored.waveStrength == original.waveStrength);
}

void CheckTreeCulling(toy::Actor* actor, toy::VisualComponent* board, toy::VisualComponent* shadow)
{
    // 幹だけが画面外でも、樹冠と足元の影が見える範囲なら描画する。
    actor->ComputeWorldTransform();
    toy::VisualComponent* visuals[] = {board, shadow};
    toy::FrameQueue frame;
    toy::FrameQueueBuilder builder{frame, [](const auto&) { return 0; }};
    std::array<Matrix4, toy::kShadowCascadeCountMax> lights;
    lights.fill(Matrix4::Identity);
    const auto position = actor->GetPosition();
    const auto viewAt = [&](float x) {
        const auto center = position + Vector3(x, 0, 0);
        return Matrix4::CreateLookAt(center - Vector3(0,0,10), center, Vector3::UnitY)
             * Matrix4::CreateOrtho(2, 40, .1f, 30);
    };
    builder.Build(visuals, viewAt(3.25f), lights);
    CHECK(frame.queue.Items().size() == 2);
    builder.Build(visuals, viewAt(100.f), lights);
    CHECK(frame.queue.Items().empty());
}

void CheckObjectRendering(toy::Application& app)
{
    toy::StandaloneActor actor(&app);
    auto* mesh = actor.CreateComponent<toy::MeshComponent>();
    ObjectDesc draft;
    CHECK(!draft.useSceneRendering);
    draft.toon = true;
    draft.outline = {1.05f, Vector3::UnitX, Vector3::UnitY, 2.f};
    const auto local = draft;
    ApplyObjectMesh(*mesh, draft);
    actor.Tick(1.f);
    CHECK(mesh->GetContourColor() == Vector3(.5f, .5f, 0.f));

    // プレビュー中は個別の色変化が共通画風を上書きしない。
    draft.useSceneRendering = true;
    ApplyObjectMesh(*mesh, draft);
    MeshRenderStyle style;
    style.outlineColor = Vector3::UnitZ;
    style.Apply(*mesh);
    actor.Tick(.5f);
    CHECK(!mesh->GetToon() && mesh->GetContourFactor() == 1.f);
    CHECK(mesh->GetContourColor() == Vector3::UnitZ);
    draft.useSceneRendering = false;
    CHECK(draft == local);
    ApplyObjectMesh(*mesh, draft);
    actor.Tick(.5f);
    CHECK(mesh->GetToon() && mesh->GetContourFactor() == 1.05f);
    CHECK(mesh->GetContourColor() == Vector3(.25f, .75f, 0.f));
    draft.outline.cycleSec = 0.f;
    ApplyObjectMesh(*mesh, draft);
    actor.Tick(1.f);
    CHECK(mesh->GetContourColor() == Vector3::UnitX);
}

void CheckFieldBoundary(toy::Application& app)
{
    toy::ActorHandle bunny{};
    smoke::Field field;
    field.OnEnemySpawned("Bunny", [&](Character& enemy)
    {
        bunny = enemy.GetActorHandle();
        auto* mesh = bunny.Resolve()->GetComponent<toy::SkeletalMeshComponent>();
        CHECK(mesh && mesh->GetToon());
        mesh->SetContourColor(Vector3::UnitX);
        auto& runtime = field.GetEnvironment()->Runtime();
        auto& style = runtime.Settings().meshRendering.characterOverrides["Bunny"];
        style.toon = false;
        style.outlineFactor = 1.03f;
        style.outlineColor = Vector3::UnitY;
        runtime.Apply(false);
    });
    field.Init({&app});
    CHECK(bunny.Resolve());
    const auto* spawned = bunny.Resolve()->GetComponent<toy::SkeletalMeshComponent>();
    CHECK(!spawned->GetToon() && spawned->GetContourFactor() == 1.03f);
    CHECK(spawned->GetContourColor() == Vector3::UnitX);
    CHECK(field.hero && field.GetPlayArea());
    tests::CheckCharacterRendering(*field.hero, true, 1.f);
    {
        auto& runtime = field.GetEnvironment()->Runtime();
        auto& rendering = runtime.Settings().meshRendering;
        const auto base = rendering;
        auto next = base;
        const auto& objects = field.GetSceneLayoutDesc()->staticObjects;
        const auto brick = std::ranges::find(objects, "Object/Brick", &PlacementDesc::type);
        CHECK(brick != objects.end());
        const auto* binding = field.FindPreviewTarget(brick->position);
        CHECK(binding && binding->actor.Resolve());
        auto* prop = binding->actor.Resolve()->GetComponent<toy::MeshComponent>();
        CHECK(prop && prop->GetToon() && prop->GetContourFactor() == 1.f);
        auto* direct = field.CreateActor<toy::Actor>();
        auto* visual = direct->CreateComponent<toy::MeshComponent>();
        field.UseSceneRendering(*direct);
        CHECK(visual->GetToon());
        visual->SetContourColor(Vector3::UnitZ);
        next.characterOverrides["Momotaro"].toon = false;
        next.defaults.outlineFactor = 1.04f;
        auto* mesh = field.hero->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
        mesh->SetContourColor(Vector3::UnitX);
        next.defaults.outlineColor = Vector3::UnitY;
        rendering = next;
        runtime.Apply(false);
        CHECK(!mesh->GetToon() && mesh->GetContourFactor() == 1.04f && mesh->GetContourColor() == Vector3::UnitX);
        CHECK(prop->GetToon() && prop->GetContourFactor() == 1.04f && prop->GetContourColor() == Vector3::UnitY);
        rendering.defaults.toon = false;
        runtime.Apply(false);
        CHECK(!prop->GetToon());
        CHECK(!visual->GetToon() && visual->GetContourFactor() == 1.04f);
        CHECK(visual->GetContourColor() == Vector3::UnitZ);
        const auto handle = direct->GetHandle();
        direct->DestroyActor();
        CHECK(!handle.Resolve());
        rendering = base;
        runtime.Apply(false);
        CHECK(mesh->GetContourColor() == Vector3::UnitX);
        CHECK(prop->GetToon() && prop->GetContourFactor() == 1.f);
        mesh->SetContourColor(base.defaults.outlineColor);
        tests::CheckCharacterRendering(*field.hero, true, 1.f);
    }
    {
        using Section = toy::UnlitMeshComponent;
        auto* actors = app.GetActorManager();
        const auto before = actors->ActorsWith<Section>().size();
        field.GetStage().CreatePlayAreaBoundary(Vector3::UnitX);
        const auto after = actors->ActorsWith<Section>();
        CHECK(after.size() == before + 1);
        const auto sections = after.back().Resolve()->GetAllComponents<Section>();
        CHECK(!sections.empty());
        for (auto* section : sections) CHECK(section->GetDisableFrustumCulling());
        field.GetStage().UpdatePlayAreaBoundary(field.GetPlayArea()->min);
        CHECK(std::ranges::any_of(sections, [](auto* s) { return s->GetAlphaMultiplier() > 0.f; }));
    }
    CHECK(field.CaptureActor("FieldMirror") && field.CaptureActor("FieldWater"));
    CHECK(!field.StaticObjects().contains("Capture/PlayerCamera"));
    field.ReloadDefinitions(toy::kit::SceneReloadScope::SpawnAssets);
    CHECK(field.CapturePresets().size() == 2 && field.StaticObjects().contains("Capture/FieldMirror"));
    auto* mirror = field.CaptureActor("FieldMirror")->GetComponent<MountedCapture>();
    CHECK(mirror && mirror->GetColorTexture()->GetWidth() == 256);
    const auto area = *field.GetPlayArea();
    CHECK(field.GetSceneLayoutDesc() && !field.GetSceneLayoutDesc()->playArea);
    CHECK(field.StaticObjects().contains("Object/Tree"));
    const auto& objects = field.GetSceneLayoutDesc()->staticObjects;
    const auto tree = std::ranges::find(objects, "Object/Tree", &PlacementDesc::type);
    CHECK(tree != objects.end());
    const auto* preview = field.FindPreviewTarget(tree->position);
    CHECK(preview && preview->actor.Resolve());
    auto* actor = preview->actor.Resolve();
    auto* board = actor->GetComponent<toy::BillboardComponent>();
    CHECK(board && board->GetTexture() && board->GetFacing() == toy::BillboardFacing::YAxis);
    auto* shadow = actor->GetComponent<toy::FootSpriteComponent>();
    CHECK(shadow && shadow->IsVisible());
    toy::RenderQueue shadows;
    shadow->GatherRenderItems(shadows);
    CHECK(shadows.Items().size() == 1);
    const auto treeDef = ReadObject(app.GetAssetManager()->ResolvePath(toy::Mount::Definitions, "Objects/Tree.json"));
    CHECK(treeDef.simpleShadow && treeDef.shadowMode == SimpleShadowMode::Directional);
    CHECK(actor->GetScale() == .02f && actor->GetComponent<toy::GravityComponent>());
    auto* collider = actor->GetComponent<toy::ColliderComponent>();
    CHECK(collider && collider->GetFlags() == (toy::C_WALL | toy::C_FOOT));
    const auto box = collider->GetBoundingVolume()->GetAABB();
    CHECK(box->min == Vector3(-100,-256,-4) && box->max == Vector3(100,200,4));
    CheckTreeCulling(actor, board, shadow);
    CheckOceanPanel(field, app);
    // 基準距離を維持し、ゲーム中の天候変更にも倍率を一度だけ適用する。
    auto* env = field.GetEnvironment();
    CHECK(env);
    // Gear と同じ上書き保存で、明示した false から Default に戻せることを確認する。
    {
        namespace fs = std::filesystem;
        const auto dir = fs::temp_directory_path() / ("ToyLighting_" + std::to_string(SDL_GetTicksNS()));
        CHECK(fs::create_directory(dir));
        struct Cleanup { fs::path dir; ~Cleanup() { std::error_code ec; fs::remove_all(dir, ec); } } cleanup{dir};
        const DefinitionPaths previewPaths(dir, {dir, {}});
        const auto file = previewPaths.Resolve(DefinitionPaths::ScenePath("Field", DefinitionPaths::SceneFile::Environment));
        fs::create_directories(file.parent_path());
        fs::copy_file(field.Editing().Environment().Document().Path(), file);
        SceneEnvironment preview(app, nullptr, std::make_shared<ParticleCatalog>(ReadParticleCatalog(field.Paths())));
        EnvironmentEditing edited(preview, EnvironmentDocument(previewPaths, "Field", preview.Runtime().Settings()));
        CHECK(edited.Open(file.string()));
        auto& draft = edited.Runtime().Settings();
        draft.sky = SkyType::Weather;
        draft.lighting.automatic = false;
        CHECK(edited.Save() && edited.ReloadCurrentPreset());
        CHECK(draft.lighting.automatic == false);
        CHECK(app.GetEnvironmentSystem()->Settings().lighting.mode == toy::LightingMode::Manual);
        draft.lighting.automatic.reset();
        CHECK(edited.HasUnsavedChanges() && edited.Save() && edited.ReloadCurrentPreset());
        CHECK(!draft.lighting.automatic.has_value() && !edited.HasUnsavedChanges());
        CHECK(app.GetEnvironmentSystem()->Settings().lighting.mode == toy::LightingMode::Automatic);
        while (draft.lighting.localLights.size() < 32) CHECK(edited.Runtime().AddLight({}));
        draft.lighting.localLights.front().intensity = 4.f;
        edited.Runtime().ApplyLight(0);
        CHECK(edited.Runtime().Light(0)->GetIntensity() == 4.f);
        auto& local = draft.lighting.localLights.front();
        const auto saved = local;
        const auto registered = app.GetRenderer()->GetLightingManager()->GetPointLights().size();
        local.type = LocalLightType::Spot;
        local.target = local.position + Vector3::UnitZ;
        edited.Runtime().ApplyLight(0);
        CHECK(dynamic_cast<toy::SpotLightComponent*>(edited.Runtime().Light(0)));
        local = saved;
        edited.Runtime().ApplyLight(0);
        CHECK(app.GetRenderer()->GetLightingManager()->GetPointLights().size() == registered);
        edited.Runtime().Light(0)->SetIntensity(8.f);
        CHECK(edited.Save() && edited.ReloadCurrentPreset());
        CHECK(draft.lighting.localLights.size() == 32 && edited.Runtime().Light(31));
        CHECK(draft.lighting.localLights.front().intensity == 4.f);
        CHECK(edited.Runtime().Light(0)->GetIntensity() == 4.f && !edited.HasUnsavedChanges());
        draft.sky = SkyType::Space;
        edited.Runtime().Apply(false);
        CHECK(app.GetEnvironmentSystem()->Settings().lighting.mode == toy::LightingMode::Manual);
    }
    auto& settings = env->Runtime().Settings();
    settings.sky = SkyType::Weather;
    settings.weather.type = toy::WeatherType::RAIN;
    settings.fog.base.MinDist = 2.f;
    settings.fog.base.MaxDist = 200.f;
    settings.fog.distanceScale = 2.f;
    settings.fog.weatherEnabled = true;
    env->Runtime().Apply(false);
    env->Runtime().Apply(false);
    auto lights = app.GetRenderer()->GetLightingManager();
    CHECK(std::abs(lights->GetFogMaxDist() - 240.f) < .001f);
    app.GetEnvironmentSystem()->SetWeather(toy::WeatherType::STORM);
    env->Runtime().Update(0);
    CHECK(std::abs(lights->GetFogMaxDist() - 120.f) < .001f);
    CHECK(settings.fog.base.MaxDist == 200.f && lights->GetFogMinDist() == 2.f);
    CHECK(std::abs(area.min.x + 99.f) < .001f && std::abs(area.max.z - 99.f) < .001f);
    // 中心だけでなく、足元の前後左右も地形上に残ることを確認する。
    for (float x : {-150.f, 0.f, 150.f})
    {
        for (float z : {-150.f, 0.f, 150.f})
        {
            if (x == 0 && z == 0)
            {
                continue;
            }
            field.hero->SetPosition(Vector3(x, 10, z));
            const auto p = field.hero->GetPosition();
            CHECK(p.x == std::clamp(x, area.min.x, area.max.x));
            CHECK(p.z == std::clamp(z, area.min.z, area.max.z));
            toy::GroundHit hit;
            for (const auto& offset : {Vector3::Zero, Vector3::UnitX, Vector3::UnitZ,
                                       Vector3::UnitX * -1.f, Vector3::UnitZ * -1.f})
            {
                CHECK(app.GetPhysWorld()->Terrain().HighestAt(p + offset * .5f, hit));
            }
        }
    }
    auto shared = ParseHudLayout(R"({"version":1,"id":"Field","slots":[
        {"id":"MirrorView","type":"Image","captureId":"FieldMirror","layout":{"size":[128,128]}}
    ]})");
    field.Hud().SetLayout(shared, toy::GetUIRootRect(app.GetRenderer()));
    field.Tick(0);
    CHECK(!field.HudCaptureActor("FieldMirror") && field.CaptureActor("FieldMirror"));
    field.Unload();
    CHECK(!field.GetStage().GetTerrainArea() && !field.GetPlayArea());
    toy::GroundHit removed;
    CHECK(!app.GetPhysWorld()->Terrain().HighestAt(area.min, removed));
    CHECK(!field.CaptureActor("FieldMirror"));
    app.GetActorManager()->Finalize();

    // カメラ専用の配置に本編の Phases.json を読み込まないよう、テスト固有の ID を使う。
    struct CaptureScene : IScene
    {
        CaptureScene() : IScene("CaptureTest") {}
        Character* player = nullptr;
        void DefineWorld() override
        {
            // 本編の HUD 編集に依存せず、カメラの生成と再読み込みを検証する。
            SetHudLayout(ParseHudLayout(R"({"version":1,"id":"CaptureTest","slots":[
                {"id":"View","type":"Image","capturePreset":"PlayerCamera","layout":{"size":[320,180]}}
            ]})"));
            toy::kit::SceneCaptureDesc custom;
            custom.id = "CodeOnlyCamera";
            custom.camera.width = 384;
            RegisterSceneCapture(custom);
            SceneLayoutDesc layout;
            layout.capturePresets = {"CodeOnlyCamera", "PlayerCamera", "Mirror", "Water", "Monitor", "RearView", "MiniMap"};
            SetLayout(std::move(layout));
            CHECK(Captures().empty() && !HudCaptureActor("PlayerCamera"));
        }
        void ConfigureCapture(toy::kit::SceneCaptureDesc& preset) override
        {
            CHECK(preset.id != "CodeOnlyCamera");
            if (preset.id == "MiniMap") preset.camera.width = 192;
        }
        void SpawnCharacters() override { player = SpawnLayoutPlayer("Momotaro", {}); }
    } scene;
    scene.Init({&app});
    CHECK(scene.CapturePresets().size() == 7 && scene.Captures().empty());
    CHECK(scene.CapturePresets().at("CodeOnlyCamera").camera.width == 384);
    CHECK(scene.CapturePresets().at("PlayerCamera").material == toy::SurfaceMode::Monitor);
    CHECK(!scene.HudCaptureActor("MiniMap"));
    auto* camera = scene.HudCaptureActor("PlayerCamera");
    CHECK(camera && !camera->GetComponent<toy::RenderSurfaceComponent>());
    auto* capture = camera->GetComponent<MountedCapture>();
    CHECK(capture && scene.player && capture->attachment.hideTarget);
    scene.player->SetPosition(Vector3(3, 1, 4));
    CHECK(capture->ApplyPose() && camera->GetPosition() == Vector3(3, 4, 4));
    CHECK((camera->GetForward() + scene.player->GetForward()).LengthSq() < .0001f);
    CHECK(capture && capture->GetColorTexture() && capture->GetColorTexture()->GetWidth() == 320);
    CHECK(std::ranges::any_of(scene.Hud().Images(), [](const auto& image) {
        return image.capturePreset == "PlayerCamera" && image.visible;
    }));
    auto* hero = app.GetActorManager()->Create<toy::Actor>();
    auto* mesh = hero->CreateComponent<toy::SkeletalMeshComponent>();
    mesh->SetMesh(app.GetAssetManager()->GetMesh(toy::Mount::ToyKit, "Models/Hero/hero_m.gltf"));
    if (auto* player = mesh->Animation())
    {
        player->Play(0);
    }
    mesh->OnUpdate(.05f);
    capture->attachment.mode = CaptureMount::FollowBone;
    capture->attachment.bone = "skull";
    capture->attachment.position = Vector3::Zero;
    capture->Bind(hero->GetHandle());
    CHECK(capture->ApplyPose());
    const auto head = camera->GetPosition();
    hero->SetPosition(Vector3(1, 2, 3));
    CHECK(capture->ApplyPose());
    CHECK((camera->GetPosition() - head - hero->GetPosition()).LengthSq() < .0001f);
    // 非表示指定は対象のキャプチャだけに作用し、次の通常描画に持ち越さない。
    struct Probe : toy::VisualComponent
    {
        explicit Probe(toy::Actor* actor) : VisualComponent(actor, 0) {}
        void GatherRenderItems(toy::RenderQueue&) override { ++calls; }
        void GatherShadowItems(toy::RenderQueue&) override { ++shadowCalls; }
        int shadowCalls = 0;
        int calls = 0;
    };
    auto* first = hero->CreateComponent<Probe>();
    auto* second = camera->CreateComponent<Probe>();
    toy::VisualComponent* visuals[] = {first, second};
    toy::FrameQueue frame;
    toy::FrameQueueBuilder builder{frame, [](const auto&) { return 0; }};
    std::array<Matrix4, toy::kShadowCascadeCountMax> lightMatrices;
    lightMatrices.fill(Matrix4::Identity);
    second->SetEnableShadow(true);
    builder.Build(visuals, Matrix4::Identity, lightMatrices, hero);
    CHECK(first->calls == 0 && second->calls == 1);
    builder.Build(visuals, Matrix4::Identity, lightMatrices);
    CHECK(first->calls == 1 && second->calls == 2);
    CHECK(second->shadowCalls == 2);
    builder.Build(visuals, Matrix4::Identity, {});
    CHECK(second->calls == 3 && second->shadowCalls == 2);
    hero->DestroyActor();
    const auto root = toy::GetUIRootRect(app.GetRenderer());
    auto layout = ParseHudLayout(R"({"version":1,"id":"CaptureTest","slots":[
        {"id":"A","type":"Image","capturePreset":"MiniMap","layout":{"size":[100,100]}},
        {"id":"B","type":"Image","capturePreset":"MiniMap","layout":{"size":[200,200]}}
    ]})");
    scene.Hud().SetLayout(layout, root);
    scene.Tick(0);
    auto* map = scene.HudCaptureActor("MiniMap");
    CHECK(map && !scene.HudCaptureActor("PlayerCamera"));
    CHECK(map->GetComponent<MountedCapture>()->GetColorTexture()->GetWidth() == 192);
    CHECK((map->GetForward() - Vector3::UnitY).LengthSq() < .0001f);
    layout.slots.pop_back();
    scene.Hud().SetLayout(layout, root);
    scene.Tick(0);
    CHECK(map == scene.HudCaptureActor("MiniMap"));
    scene.Hud().SetLayout({}, root);
    scene.Tick(0);
    CHECK(!scene.HudCaptureActor("MiniMap"));
    scene.ReloadDefinitions(toy::kit::SceneReloadScope::Hud);
    scene.Tick(0);
    auto finalCamera = scene.HudCaptureActor("PlayerCamera")->GetHandle();
    scene.Unload();
    CHECK(!finalCamera.Resolve() && scene.CapturePresets().empty());
    app.GetActorManager()->Finalize();
}

struct SmokeApp : toy::Application
{
    Room room;
    int frame = 0;
    SmokeApp() { game_entry::ProjectData::Mount(*GetAssetManager(), "Game/OniTaiji"); }

    void InitGame() override
    {
#if TOY_ENABLE_OPENGL
        if (SDL_GL_GetCurrentContext())
        {
            GetRenderer()->SetVSync(false);
        }
#endif
        if (std::getenv("TOY_TEST_AUDIO_LIFETIME"))
        {
            // 音源を複製せず、同じ曲を二つのマウントから読み分ける。
            auto& manager = *GetAssetManager();
            const auto original = *manager.FindMount(toy::Mount::Assets);
            const auto definitions = *manager.FindMount(toy::Mount::Definitions);
            manager.Mount(toy::Mount::Assets, definitions.root, definitions.directories);
            using toy::MusicLayer;
            const std::string path = "BGM/Field/Snowfield.ogg";
            auto assets = GetAssetManager()->GetMusic(toy::Mount::Assets, path);
            auto studio = GetAssetManager()->GetMusic(toy::Mount::Definitions, path);
            CHECK(assets && studio && assets != studio);
            auto& audio = *GetAudioSystem();
            SceneAudioDesc song{BGMMode::Play, path, 0, 0};
            const auto baseline = assets.use_count();
            CHECK(SceneAudio::Play(audio, MusicLayer::Scene, song));
            CHECK(assets.use_count() == baseline + 1);
            song.file = "Definitions/" + path;
            const auto beforePreview = studio.use_count();
            CHECK(SceneAudio::Play(audio, MusicLayer::Preview, song));
            CHECK(studio.use_count() == beforePreview + 1);
            CHECK(!audio.IsPlaying(MusicLayer::Scene) && audio.IsPlaying(MusicLayer::Preview));
            audio.SetLayerVolume(MusicLayer::Preview, 0);
            audio.StopAllMusic();
            CHECK(assets.use_count() == baseline && studio.use_count() == beforePreview);
            SceneAudio sceneAudio;
            sceneAudio.Apply(&audio, song);
            CHECK(studio.use_count() == beforePreview + 1);
            sceneAudio.ApplyPhase(SceneAudioDesc{BGMMode::Play, path, 0, 0});
            CHECK(assets.use_count() == baseline + 1 && studio.use_count() == beforePreview);
            CHECK(sceneAudio.Settings() == song);
            sceneAudio.ApplyPhase(SceneAudioDesc{});
            CHECK(assets.use_count() == baseline + 1);
            sceneAudio.ApplyPhase(SceneAudioDesc{.mode = BGMMode::Stop});
            CHECK(!audio.IsPlaying(MusicLayer::Scene));
            sceneAudio.ApplyPhase(std::nullopt);
            CHECK(studio.use_count() == beforePreview + 1);
            sceneAudio.Release();
            audio.StopAllMusic();
            audio.SetMusicEnabled(false);
            CHECK(!SceneAudio::Play(audio, MusicLayer::Scene, song));
            audio.SetMusicEnabled(true);
            manager.Mount(toy::Mount::Assets, original.root, original.directories);
        }
        gameplay::CheckCombat(*this);
        gameplay::CheckCharacters(*this);
        gameplay::CheckSkyAndWeather(*this);
        gameplay::CheckFootPlane(*this);
        gameplay::CheckSimpleShadow(*this);
        CheckOcean(*this);
        CheckObjectRendering(*this);
        CheckFieldBoundary(*this);
        gameplay::CheckCharacterLights(*this);
        gameplay::CheckLocalLights(*this);
        gameplay::CheckProjectile(*this);
        CheckMenus(*this);

        // GameFlow が Application と同じ寿命でも、TTF_Quit 前にメニューのフォントを手放す。
        GameFlow flow(this);
        std::weak_ptr<toy::TextFont> font;
        {
            PauseMenuDesc pause;
            pause.list.font = std::make_shared<toy::TextFont>();
            font = pause.list.font;
            flow.EnablePauseMenu(pause);
        }
        CHECK(!font.expired());
        flow.Shutdown();
        GetActorManager()->Finalize();
        CHECK(font.expired());

        CheckPhasedPickup(*this);
        room.Init({this});
        CHECK(room.Dialogue() && room.Hud().Text(StandardHud::InteractionHint));
        const HudLayoutDesc emptyHud{"Room", {}};
        const auto issues = room.CheckScene({.hud = &emptyHud});
        CHECK(std::ranges::any_of(issues, [](const auto& s) { return s.find("DialogueBox") != std::string::npos; }));
        CHECK(std::ranges::none_of(issues, [](const auto& s) { return s.find("InteractionHint") != std::string::npos; }));
        room.gauge->SetValue(1, 2);
        HudLayoutDesc layout;
        HudSlotDesc slot{.id = "MP", .type = HudSlotType::Gauge};
        slot.layout.size = Vector2(400, 32);
        layout.slots.push_back(slot);
        room.Hud().SetLayout(layout, {Vector2::Zero, Vector2(1280, 720)});
        CHECK(!room.Dialogue() && !room.Hud().Text(StandardHud::InteractionHint));
        CHECK(room.gauge->Ratio() == .5f);
        CHECK(room.arrivals == 0);
        CheckStudioHud(room);
        CHECK(room.Dialogue() && room.Hud().Text(StandardHud::InteractionHint));
        CHECK(room.arrivals == 1);
        room.CheckCollect();
        CHECK(room.UseFixedCamera(Vector3(0,26,-19), Vector3::Zero));
        auto* fixed = GetCameraManager()->GetActiveCamera();
        room.hero->OnPlayModeChanged().Emit(PlayModeEvent{false});
        CHECK(fixed && GetCameraManager()->GetActiveCamera() == fixed);

        // 攻撃の進捗で判定を開き、復帰ブレンド中には操作を戻して判定を閉じる。
        room.ProcessInput({});
        CHECK(room.mp.TryConsume(5));
        room.hero->SetAnimationSpeed(1.f);
        CHECK(room.hero->PlayAttack(13, {.blendIn = .1f, .blendOut = .2f, .next = 17},
                                   {.3f, .55f, 3.f, 2.f}));
        auto* actor = room.hero->GetActorHandle().Resolve();
        CHECK(actor);
        auto* skin = actor->GetComponent<toy::SkeletalMeshComponent>();
        CHECK(skin && skin->Animation() && skin->Animation()->IsPlayingOnce());
        auto* anim = skin->Animation();
        const auto attack = anim->CurrentClip();
        const float length = skin->GetMesh()->GetAnimationClips().at(attack).mDurationSeconds;
        anim->Update(length * .4f);
        anim->Update(0.f);
        GetActorManager()->Update(0.f, false);
        CHECK(room.hero->IsAttackColliderActive());
        anim->Update(length);
        GetActorManager()->Update(0.f, false);
        CHECK(anim->FadeSource() == attack && anim->IsLooping());
        CHECK(room.hero->IsMovable() && !room.hero->IsAttackColliderActive());
        room.mp.Restore(5);
        room.Unload();
        GetActorManager()->Finalize();
        room.Init({this});
        CHECK(room.hero->AutoCameraEnabled());
    }
    float dialogueTime = 0.f;
    float mLightning{};
    void UpdateGame(float dt) override
    {
        if (frame == 0)
        {
            auto& environment = room.EnsureEnvironment();
            environment.Runtime().Settings().particles = {{.type = "Snow"}};
            environment.ApplyParticleSettings();
            environment.Runtime().RestartParticles();
            GetEnvironmentSystem()->SetWeather(toy::WeatherType::RAIN);
            GetEnvironmentSystem()->TransitionWeather(toy::WeatherType::STORM, 1.f, 5.f);
            room.ProcessInput({});
            CHECK(room.mp.TryConsume(5));
            room.Tick(dt);
            CHECK(room.arrivals == 2);
            room.CheckCollect();
            CHECK(room.gauge->Ratio() == .75f);
        }
        if (frame == 1)
        {
            CHECK(room.CurrentInteraction() && room.CurrentInteraction()->prompt.ends_with("話しかける"));
            room.ProcessPlayerInput({}, true);
            CHECK(!room.CurrentInteraction() && !room.Dialogue()->IsPlaying());
            room.ProcessPlayerInput({}, true);
            room.Tick(dt);
            CHECK(room.activations == 1);
            CHECK(room.Dialogue()->IsPlaying() && GetUIStack()->IsGamePaused());
            CHECK(room.PlayerRuntime()->Machine().Current() == "Dialogue" && room.PlayerRuntime()->Machine().Elapsed() == 0);
        }
        if (frame == 2)
        {
            CHECK(!GetUIStack()->IsEnvironmentPaused());
            dialogueTime = GetEnvironmentSystem()->EffectSeconds();
            auto* system = GetEnvironmentSystem();
            mLightning = system->State().dome.lightning;
            const float remaining = system->WeatherFadeRemaining();
            CHECK(remaining > 0.f && remaining < 5.f);
            auto& runtime = room.EnsureEnvironment().Runtime();
            runtime.Settings().lighting.intensity = .75f;
            runtime.Apply(false, runtime.CurrentWeather());
            CHECK(system->WeatherFadeRemaining() == remaining);
            CHECK(system->State().dome.lightning == mLightning);
            const auto fog = system->State().fog.MaxDist;
            {
                EnvironmentRuntime temporary(*this);
                system->SetWeather(toy::WeatherType::CLEAR);
                CHECK(system->WeatherFadeRemaining() == 0.f);
            }
            CHECK(system->WeatherFadeRemaining() == remaining);
            CHECK(system->State().fog.MaxDist == fog && system->State().dome.lightning == mLightning);
            toy::ParticleComponent* snow = nullptr;
            for (auto* visual : GetRenderer()->VisualComponents())
            {
                if (auto* effect = dynamic_cast<toy::ParticleComponent*>(visual);
                    effect && effect->GetOwner()->GetActorID() == "Snow")
                {
                    snow = effect;
                }
            }
            CHECK(snow);
            const float before = snow->Emitter().Elapsed();
            int delivered = 0;
            auto slot = room.GetEventBus().ConnectSlot("Item.Collected", [&](auto&) { ++delivered; });
            room.GetEventBus().EmitSignal("Item.Collected", {{"itemId", "PauseProbe"}});
            CHECK(delivered == 0);
            room.Tick(dt);
            CHECK(delivered == 1);
            CHECK(std::abs(snow->Emitter().Elapsed() - before - dt) < 0.00001f);
            auto* box = dynamic_cast<toy::MessageBoxActor*>(GetUIStack()->GetTop());
            CHECK(box);
            box->SetKeepEnvironmentRunning(false);
            const float paused = snow->Emitter().Elapsed();
            room.Tick(dt);
            CHECK(snow->Emitter().Elapsed() == paused);
            box->SetKeepEnvironmentRunning(true);
        }
        if (frame == 3)
        {
            CHECK(GetUIStack()->IsGamePaused());
            CHECK(GetEnvironmentSystem()->EffectSeconds() > dialogueTime);
            CHECK(GetEnvironmentSystem()->State().dome.lightning > mLightning);
            auto* box = dynamic_cast<toy::MessageBoxActor*>(GetUIStack()->GetTop());
            CHECK(box && box->IsOpen());
            box->Hide();
            CHECK(box->IsOpen());
            const auto root = toy::GetUIRootRect(GetRenderer());
            const auto layout = room.Hud().Layout();
            room.Hud().SetLayout(layout, root);
            CHECK(room.Dialogue()->IsPlaying());
            room.Hud().SetLayout({}, root);
            CHECK(!room.Dialogue() && !box->IsOpen() && !GetUIStack()->IsGamePaused());
            CHECK(!GetCameraManager()->HasTemporaryView());
            room.Hud().SetLayout(layout, root);
            CHECK(room.Dialogue() && !room.Dialogue()->IsPlaying());
            room.ProcessPlayerInput({}, true);
            room.Tick(dt);
            CHECK(room.activations == 2 && room.Dialogue()->IsPlaying());
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&quit));
        }
        ++frame;
    }
    void ShutdownGame() override
    {
        room.Unload();
        CHECK(!GetUIStack()->IsGamePaused() && !GetCameraManager()->HasTemporaryView());
    }
};
} // namespace

int CharacterWorkflow(bool writing, bool combatOnly = false);

int main(int argc, char** argv)
{
    if (argc > 1)
    {
        toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    }
    if (argc == 3 && std::string_view(argv[2]) == "--combat-actions")
    {
        return CharacterWorkflow(false, true);
    }
    if (argc == 3 && std::string_view(argv[2]) == "--workflow-write")
    {
        return CharacterWorkflow(true);
    }
    if (argc == 3 && std::string_view(argv[2]) == "--workflow-read")
    {
        return CharacterWorkflow(false);
    }
    SmokeApp app;
    if (!app.Initialize())
    {
        return 1;
    }
    app.RunLoop();
    app.Shutdown();
    CHECK(app.frame >= 3);
    std::cout << "GameplaySmoke passed\n";
}
