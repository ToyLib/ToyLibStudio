#include "../../ToyLib/src/Input/InputDevices.h"
#include "TestSupport.h"
#include "TestBody.h"
#include "KitGameplay/Cooldown.h"
#include "KitScenario/DialogueShot.h"
#include "KitScenario/DialogueController.h"
#include "ToyLib.h"
#include "Render/VK/VKRenderer.h"
#include "Physics/BoundingVolumeComponent.h"
#include <cmath>
#include "Input/Shortcuts.h"
#include "KitCore/GameApplication.h"
#include "GearEditor/SceneViewer.h"
#include "GearDebug/DebugMonitor.h"
#include "KitScene/IScene.h"
#include <optional>
#include "KitObject/EffectActor.h"

namespace tests {
namespace {
using namespace toy::kit;

void GameApplicationLifecycle()
{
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
        std::string ConfigureGame(GameFlow& flow) override
        {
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
    app.InitGame();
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
    app.ShutdownGame();
    CHECK(!app.GetUIStack()->IsGamePaused());
}

void FlowFiles()
{
    namespace fs = std::filesystem;
    const auto sample = fs::path(__FILE__).parent_path().parent_path().parent_path()
        / "Game/OniTaiji/Studio/GameFlow.json";
    auto flow = FlowDefinition::Load(sample);
    const auto dir = fs::temp_directory_path() / ("FlowTest_" + std::to_string(SDL_GetTicksNS()));
    const auto file = dir / "GameFlow.json";
    flow.Save(file, nullptr);
    auto original = FlowDefinition::Load(file);
    flow.initial = "Snow";
    flow.Save(file, &original);
    CHECK(FlowDefinition::Load(file).initial == "Snow");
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
    CHECK(rejects([&] { original.Save(file, &original); }));
    auto& routes = flow.scenes.at("Snow").routes;
    routes.push_back({"TestRoute", "Unknown"});
    CHECK(rejects([&] { flow.Validate(); }));
    routes.back().target = "Title";
    routes.push_back({"TestRoute", "Field"});
    CHECK(rejects([&] { flow.Validate(); }));
    fs::remove_all(dir);
}

void SceneFlowLifecycle()
{
    struct Room : IScene
    {
        const char* GetSceneID() const override { return "Room"; }
    };
    struct Redirect : IScene
    {
        void SpawnCharacters() override { RequestChange("Alias"); }
    };
    using Event = GameFlow::SceneEvent;
    toy::Application app;
    GameFlow flow(&app);
    CHECK(!flow.CurrentScene() && !flow.CanRequestChange() && !flow.IsSceneReady());
    CHECK(flow.RegisterScene<Room>("Alias"));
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
    CHECK(std::string(flow.CurrentScene()->GetSceneID()) == "Room");
    CHECK(!flow.IsSceneReady() && flow.CanRequestChange() && events.empty());
    flow.Update(2);
    CHECK(!flow.RequestChange("Missing"));
    CHECK(flow.RequestRestart() && !flow.RequestRestart());
    CHECK(flow.RequestChange("Redirect"));
    CHECK((events == std::vector{Event::Ready, Event::ChangeAccepted}));
    for (int i = 0; i < 3; ++i)
    {
        flow.Update(2);
    }
    CHECK(!flow.CurrentScene() && flow.CurrentRegisteredID().empty() && flow.CanRequestChange());
    flow.Update(2);
    flow.Update(2);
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
    CHECK(direct.IsSceneReady() && direct.CurrentRegisteredID().empty() && !direct.RequestRestart());
    direct.RequestChange(std::make_unique<IScene>());
    for (int i = 0; i < 5; ++i)
    {
        direct.Update(2);
    }
    CHECK(direct.IsSceneReady());
    direct.Shutdown();
    CHECK(events.size() == 5);
}

void SceneSelection()
{
    struct Room : IScene
    {
        int* visits;
        explicit Room(int* count) : visits(count) {}
        void SpawnCharacters() override { ++*visits; }
        using IScene::EmitSignal;
        bool Go(const std::string& id) { return RequestChange(id); }
    };
    int visits = 0;
    Room* room = nullptr;
    toy::Application app;
    GameFlow flow(&app);
    CHECK(flow.RegisterScene("Room", [&] {
        auto next = std::make_unique<Room>(&visits);
        room = next.get();
        return next;
    }));
    CHECK(flow.RegisterScene<IScene>("Lobby"));
    CHECK(!flow.RegisterScene<IScene>("Room"));
    CHECK(!flow.RegisterScene<IScene>(""));
    CHECK(!flow.SetInitialScene("Unknown"));
    FlowDefinition definition;
    definition.initial = "Room";
    definition.scenes["Room"].routes.push_back({"Exit", "Lobby"});
    definition.scenes["Lobby"] = {};
    CHECK(flow.StartFlow(definition) && visits == 1 && room->CanReload());
    flow.Update(2);
    auto press = [&](SDL_Scancode key) {
        toy::detail::InputDevices devices;
        toy::InputState input;
        bool down[SDL_SCANCODE_COUNT]{};
        down[key] = true;
        devices.SampleKeyboard(input, down, {});
        auto* gui = app.GetApplicationUI();
        if (gui && gui->ProcessInput(input))
        {
            return true;
        }
        flow.ProcessInput(input);
        return false;
    };
    press(SDL_SCANCODE_F9);
    CHECK(app.GetUIStack()->IsEmpty());
    app.SetDeveloperMode(true);
    const auto studio = std::filesystem::temp_directory_path() / ("SceneTools_" + std::to_string(SDL_GetTicksNS()));
    app.GetAssetManager()->Mount(toy::Mount::Studio, studio);
    press(SDL_SCANCODE_F9);
    press(SDL_SCANCODE_F10);
    CHECK(app.GetUIStack()->IsEmpty() && !app.GetUIStack()->IsGamePaused());
    CHECK(!std::filesystem::exists(studio));
    std::filesystem::create_directory(studio);
    flow.ProcessInput({});
    press(SDL_SCANCODE_F9);
    CHECK(app.GetUIStack()->IsEmpty());
    toy::DebugMonitor::Attach(app);
    auto* ui = app.GetApplicationUI();
    press(SDL_SCANCODE_F9);
    press(SDL_SCANCODE_F10);
    CHECK(app.GetUIStack()->IsEmpty());
    auto& viewer = toy::kit::SceneViewer::Attach(app, flow);
    CHECK(ui && ui == app.GetApplicationUI());
    CHECK(press(SDL_SCANCODE_F9));
    CHECK(!app.GetUIStack()->IsEmpty() && app.GetUIStack()->IsGamePaused());
    CHECK(press(SDL_SCANCODE_F10));
    CHECK(!viewer.HasSession());
    CHECK(press(SDL_SCANCODE_ESCAPE));
    CHECK(app.GetUIStack()->IsEmpty() && !app.GetUIStack()->IsGamePaused());
    press(SDL_SCANCODE_F9);
    CHECK(!room->Go("Unknown") && !app.GetUIStack()->IsEmpty());
    CHECK(!room->EmitSignal("Missing"));
    CHECK(room->EmitSignal("Exit"));
    CHECK(app.GetUIStack()->IsEmpty() && !app.GetUIStack()->IsGamePaused());
    auto finish = [&] {
        for (int i = 0; i < 5; ++i)
        {
            flow.Update(2);
        }
    };
    finish();
    CHECK(!flow.EmitSignal("Exit"));
    CHECK(flow.RequestChange("Room"));
    finish();
    CHECK(visits == 2);
    flow.RequestChange(room->CreateReload());
    finish();
    CHECK(visits == 3);
    CHECK(press(SDL_SCANCODE_F9));
    CHECK(!app.GetUIStack()->IsEmpty());
    flow.Shutdown();
    CHECK(!app.GetUIStack()->IsGamePaused() && !flow.RequestChange("Room"));
    CHECK(!press(SDL_SCANCODE_F9) && !press(SDL_SCANCODE_F10));
    std::filesystem::remove_all(studio);
}

void InteractionSelection()
{
    toy::Application app;
    Body player(app), first(app), second(app);
    first.SetPosition(Vector3{3, 0, 0});
    second.SetPosition(Vector3{0, 0, -3});
    auto* trigger = first.CreateEventTrigger({.eventID = "Open", .once = true});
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
    trigger->SetEnabled(false);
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
        void DefineUI() override
        {
            const ScenePlacement placement{.type = "Guide", .position = Vector3(1, 0, 0)};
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

void DialogueShotLifecycle()
{
    toy::Application app;
    toy::VKRenderer renderer;
    app.GetCameraManager()->BindOutput(&renderer);
    app.GetCameraManager()->SetManualView(Matrix4::CreateLookAt(Vector3(0, 2, -8), Vector3::Zero, Vector3::UnitY));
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
    IScene scene;
    DialogueShot shot(&app);
    Body hero(app), master(app);
    hero.SetPosition(Vector3(-1, 0, 0));
    const DialogueActor first{"Hero", hero.GetTargetHandle()}, second{"Master", master.GetTargetHandle()};
    const auto assets = std::filesystem::path(__FILE__).parent_path().parent_path() / "fixtures/Dialogue";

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
    auto done = [&](const std::string& signal) {
        restored();
        signals.push_back(signal);
    };
    DialogueController intro(scene, shot, display, assets);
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
    CHECK(signals.size() == 1 && signals.back() == "GoField");

    display.choices = true;
    DialogueController field(scene, shot, display, assets);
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
    CHECK(signals.size() == 2 && signals.back() == "GoSnow");

    CHECK(field.Play("Intro", first, second, done));
    shot.OnUpdate(1.f);
    decide(0);
    field.Cancel();
    shot.OnUpdate(1.f);
    restored();
    CHECK(signals.size() == 2);
    CHECK(field.Play("Talk", first, second, done));
    advance = decide;
    advance(0);
    CHECK(lines.back() == "Travel?");
    field.Cancel();
    decide(1);
    restored();
    CHECK(signals.size() == 2);

    fail = true;
    CHECK(!field.Play("Intro", first, second, done));
    restored();
    CHECK(signals.size() == 2);
}

void StandaloneEffectActor()
{
    toy::Application app;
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
    GameApplicationLifecycle();
    FlowFiles();
    SceneFlowLifecycle();
    SceneSelection();
    InteractionSelection();
    ManagedPlayer();
    SceneActorLifetime();
    DialogueShotLifecycle();
    DialoguePlayback();
    StandaloneEffectActor();
}
} // namespace tests
