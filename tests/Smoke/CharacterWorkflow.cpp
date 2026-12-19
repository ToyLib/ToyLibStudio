#include "RelayDelivery.h"
#include "TestSupport.h"
#include "ToyKit.h"
#include "ToyLib.h"
#include "KitScript/LuaBehavior.h"
#include "Utils/JsonHelper.h"
#include "../../tools/Studio/CharacterDesigner/Project.h"
#include "../../tools/Studio/CharacterDesigner/StatePanel.h"
#include "../../tools/Studio/CharacterDesigner/RuntimePreview.h"
#include "../../tools/Studio/CharacterDesigner/BehaviorTest.h"
#include "../../Game/OniTaiji/Scenes/FieldScene.h"
#include "../../Game/StarRelay/Scenes/RunScene.h"
#include "../../Game/StarRelay/Scenes/SceneChecks.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#ifdef __APPLE__
#include <mach/mach.h>
#endif

namespace {
using namespace toy::kit;
using namespace toy::kit::character;
using namespace character_designer;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
const Project oni{"Game/OniTaiji"}, relay{"Game/StarRelay"};

CharacterData Open(const Project& project, const std::string& id)
{
    const auto entries = ListCharacters(project.Characters());
    const auto file = project.Characters() / (id + ".json");
    CHECK(std::ranges::any_of(entries, [&](const auto& e) { return e.file == file; }));
    auto data = ReadCharacter(file);
    CHECK(data.id == id);
    return data;
}

// Same actor ID, graph ID and relative Lua filename in both projects. A stale
// registry, script root or parameter binding must be observable after switching.
void CheckSavedBehavior(toy::Application& app, const Project& project, bool write)
{
    const bool field = project.game == oni.game;
    const float radius = field ? 5.f : 9.f;
    const std::string game = project.game.filename().string();
    const std::string name = "TrialPreset";
    if (write)
    {
        auto data = Open(project, "Master");
        data.id = name;
        data.actions = {"ToyKit.Idle", "ToyKit.WalkToOffset"};
        auto registry = rt::CharacterRegistry::ForProject(project.game, data);
        BehaviorDraft edits;
        auto id = edits.Copy(project, "TrialPreset_Move", registry, "ToyKit.Preset.Wander");
        auto& source = *edits.scripts.at(id).draftSource;
        source.insert(source.find("self.goal = nil"), "self.project = '" + game +
                      "'\n    self.radius = ctx:param('radius')\n    ");
        rt::StateGraph draft{name, "Wait",
            {{"Wait", "ToyKit.Preset.Idle", {}, {}, "Lua"},
             {"Move", id, {}, {{"radius", radius}}, "Lua"}}, {}};
        edits.Save(project, data, draft, {}, {}, project.Characters());
    }
    const auto data = Open(project, name);
    CHECK(data.stateGraph == name);
    const auto graph = rt::ReadDefinition(project.game / "Studio/StateGraphs/TrialPreset.json");
    const auto registry = rt::CharacterRegistry::ForProject(project.game, data);
    CHECK(!registry.offline && registry.behaviors.at("ToyKit.Preset.Idle").preset);
    CHECK(!registry.behaviors.contains(field ? "StarRelay.TrialPreset_Move" : "OniTaiji.TrialPreset_Move"));
    CHECK(graph.states.at(1).behavior == game + ".TrialPreset_Move");
    CHECK(graph.states.at(1).parameters.at("radius") == radius);
    RuntimePreview preview(app, project, data, graph, Open(project, "Toby"), Vector3(8,0,0));
    preview.Update(.016f);
    CHECK(preview.lastAction.find("ToyKit.Idle") != std::string::npos);
    preview.Request(rt::Operation::Change, "Move");
    preview.Update(.016f);
    CHECK(preview.Machine().Current() == "Move");
    const auto fields = preview.InspectSelf();
    CHECK(std::ranges::find(fields, "project = " + game) != fields.end());
    CHECK(std::ranges::find(fields, "radius = " + std::to_string(radius)) != fields.end());
}

void SaveCopies()
{
    const auto assets = oni.game / "Assets";
    auto hero = Open(oni, "Toby");
    hero.id = "TrialHero";
    hero.name = "Trial hero";
    hero.player.breakDistance = 17;
    SaveCharacter(oni.Characters(), hero, false, assets);

    auto legacy = Open(oni, "Ninja");
    legacy.id = "TrialFollower";
    legacy.stateGraph.clear();
    legacy.actions.clear();
    legacy.behavior.machine.reset();
    legacy.behavior.standard = {Routine::Idle, CombatTrigger::OnSight};
    SaveCharacter(oni.Characters(), legacy, false, assets);
    CHECK(!Open(oni, "TrialFollower").behavior.machine);

    auto npc = Open(oni, "Noriko");
    npc.stateGraph.clear(); // Exercise legacy script editing on a separate fixture.
    npc.actions.clear();
    npc.behavior.standard.routine = Routine::Flee;
    npc.id = "TrialGuide";
    npc.name = "Trial guide";
    CHECK(states::Convert(npc.behavior));
    auto& m = *npc.behavior.machine;
    CHECK(states::Replace(m, 0, "Roam", false));
    m.states[0].behavior = "ToyKit.Wander";
    m.states[0].parameters = {{"radius", 3}};
    SaveScript(assets, "Scripts/TrialWatch.lua", ReadScript(assets, "Scripts/Watch.lua"), nullptr);
    states::Add(m, {"Watch", "ToyKit.Lua", "Scripts/TrialWatch.lua", {{"noticeDistance", 4}}});
    m.transitions = {{"Roam", "Watch", "ToyKit.TargetWithin", {{"distance", 6}}},
                     {"Watch", "Roam", "ToyKit.TargetBeyond", {{"distance", 8}}},
                     {"Watch", "Roam", "ToyKit.NoTarget", {}}};
    SaveCharacter(oni.Characters(), npc, false, assets);
    for (const auto* data : {&hero, &npc})
    {
        CHECK(CharacterJson(Open(oni, data->id)) == CharacterJson(*data));
        std::ofstream expected(data->id + ".expected");
        expected << CharacterJson(*data);
        CHECK(expected.good());
    }
}

struct TrialField : onitaiji::FieldScene
{
    int guides = 0, enemyCount = 0;
    std::map<std::string, IAgent*> fighters;
    using FieldScene::PlayerRuntime;
    using FieldScene::mPlayer;
    using FieldScene::mMagic;
    void DefineWorld() override
    {
        FieldScene::DefineWorld();
        // 本編と同じ生成関数を通し、各種の最初の個体だけを観測する。
        for (std::string id : {"Ninja", "TrialFollower"})
        {
            auto create = MakeCompanionFactory(StudioPaths::Character(id));
            RegisterCompanion(id, [this, id, create](toy::Application* app, const Vector3& pos, Prefab& leader) {
                auto agent = create(app, pos, leader);
                CHECK(agent);
                fighters.try_emplace(id, agent.get());
                return agent;
            });
        }
        for (std::string id : {"Cactoro", "Bunny"})
        {
            auto create = MakeEnemyFactory(StudioPaths::Character(id), EnemyTargeting::PlayerTeam);
            RegisterEnemy(id, [this, id, create](toy::Application* app, const Vector3& pos, Prefab* target) {
                auto agent = create(app, pos, target);
                ++enemyCount;
                CHECK(agent);
                fighters.try_emplace(id, agent.get());
                return agent;
            });
        }
        OnNPCSpawned("TrialGuide", [this](Prefab&) {
            ++guides;
        });
    }
};

void CheckSharedModule(toy::Application& app, CharacterData npc, const CharacterData& hero)
{
    const auto assets = oni.game / "Assets";
    const std::string module = "Scripts/TrialShared.lua";
    const std::string original = "return { offset = 1 }";
    const std::string broken = "return require('TrialMissing')";
    SaveScript(assets, module, original, nullptr);
    const std::string entry = R"lua(
        local data = require("TrialShared")
        parameters = { radius = 1 }
        function onEnter(self)
            self.value = parameters.radius + data.offset
        end
    )lua";
    SaveScript(assets, "Scripts/TrialNear.lua", entry, nullptr);
    SaveScript(assets, "Scripts/TrialFar.lua", entry, nullptr);
    npc.behavior.machine = StateMachineData{
        "Near", {{"Near", "ToyKit.Lua", "Scripts/TrialNear.lua", {{"radius", 3}}},
                 {"Far", "ToyKit.Lua", "Scripts/TrialFar.lua", {{"radius", 7}}}},
        {{"Near", "Far", "ToyKit.TargetBeyond", {{"distance", 8}}},
         {"Far", "Near", "ToyKit.TargetWithin", {{"distance", 2}}}}};
    BehaviorTest preview(app, npc, Vector3(0, 0, 5), hero);
    preview.SetPaused(true);
    auto& machine = *preview.States();
    auto enter = [&](const char* name) {
        CHECK(machine.ForceState(name));
        preview.Step();
        preview.Update(.1f);
        CHECK(machine.Current() == name);
    };
    auto value = [](LuaBehavior* lua, float expected) {
        const auto fields = lua->InspectSelf();
        CHECK(std::ranges::any_of(fields, [&](const auto& field) {
            return field.first == "value" && std::stof(field.second) == expected;
        }));
    };
    enter("Far");
    enter("Near");
    const auto files = preview.Files();
    CHECK(files.at(module).size() == 2);
    auto* near = files.at(module).at("Near").lua;
    auto* far = files.at(module).at("Far").lua;
    value(near, 4);
    value(far, 8);
    const auto elapsed = machine.Elapsed();
    const auto history = machine.History().size();
    const auto reloadStart = Clock::now();
    for (int i = 0; i < 50; ++i) CHECK(near->ReloadNPC());
    std::cout << "Lua shared reload mean_us="
              << std::chrono::duration<double, std::micro>(Clock::now()-reloadStart).count()/50 << '\n';
    const auto version = near->Preview()->revision;
    SaveScript(assets, module, broken, &original);
    preview.ReloadFile(module);
    CHECK(near->IsReady() && !near->ReloadError().empty() && far->ReloadPending());
    CHECK(near->Preview()->revision == version && near->Preview()->attempt > version);
    const auto recovery = preview.Files().at(module).at("Near");
    CHECK(recovery.LoadedSource() && *recovery.LoadedSource() == original);
    CHECK(ReadScript(assets, module) == broken);
    const std::string missing = "Scripts/TrialMissing.lua";
    CHECK(preview.Files().at(missing).at("Near").failed);
    CHECK(!near->PreviewChanged());
    value(near, 4);
    value(far, 8);
    SaveScript(assets, missing, "return { offset = 2 }", nullptr);
    CHECK(near->PreviewChanged());
    preview.Update(.6f);
    CHECK(near->ReloadError().empty() && near->Preview()->revision > version);
    CHECK(machine.Elapsed() == elapsed && machine.History().size() == history);
    value(near, 5);
    value(far, 8);
    enter("Far");
    CHECK(!far->ReloadPending() && preview.Files().at(missing).size() == 2);
    value(far, 9);
    auto& state = npc.behavior.machine->states[1];
    state.parameters["radius"] = 10;
    preview.ReloadState(state, false);
    value(far, 12);
    CHECK(!near->ReloadPending());
}

bool Published(const char* game, const char* name)
{
    return std::ranges::any_of(LuaAPIRegistry::Published(game), [&](const auto& item) { return item.name == name; });
}

void CheckDelivery(toy::Application& app)
{
    using namespace game_entry::StarRelay;
    CHECK(!Published("StarRelay", "fireBall"));
    CheckRelayDelivery(app);
    app.GetActorManager()->Finalize();
    RunScene scene;
    scene.Init({&app});
    CHECK(!scene.LayoutBlocked() && scene.NPCs().contains("Master"));
    CHECK(scene.CheckScene().empty());
    scene.Tick(.016f);
    scene.Unload();
}

struct Workflow : toy::Application
{
    struct Probe : toy::Actor
    {
        using Actor::Actor;
        float elapsed = 0;
        int updates = 0;
        void OnUpdate(float dt) override { ++updates; elapsed += dt; }
    };
    Probe* probe = nullptr;
    int frame = -3;
    toy::SimulationMode GetSimulationMode() const override
    {
        if (frame >= 0) return toy::SimulationMode::Running;
        return frame == -2 ? toy::SimulationMode::Step : toy::SimulationMode::Paused;
    }

    std::unique_ptr<TrialField> profile;
    Clock::time_point previous;
    std::vector<double> intervals;
    unsigned long long profileChecks = 0;

    void UpdateGame(float dt) override
    {
        if (profile)
        {
            const auto now = Clock::now();
            if (frame >= 30) intervals.push_back(std::chrono::duration<double, std::milli>(now-previous).count());
            previous = now;
            profile->Tick(dt);
            if (++frame == 150)
            {
                SDL_Event quit{};
                quit.type = SDL_EVENT_QUIT;
                CHECK(SDL_PushEvent(&quit));
            }
            return;
        }
        // UpdateGame で Step を消費しても、同じフレームの Actor が一度だけ進む。
        if (frame == -3) probe = GetActorManager()->Create<Probe>();
        if (frame == -2) CHECK(probe->updates == 0);
        if (frame == -1 || frame == 0)
            CHECK(probe->updates == 1 && probe->elapsed == toy::SimulationStepSeconds);
        if (frame == 0)
        {
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&quit));
        }
        ++frame;
    }

    bool writing;
    explicit Workflow(bool write) : writing(write) { oni.Mount(*GetAssetManager()); }

    void Switch(const Project& project)
    {
        GetRenderer()->WaitIdle();
        GetActorManager()->Finalize();
        GetAssetManager()->UnloadData(toy::Mount::Assets);
        GetAssetManager()->UnloadData(StudioPaths::Root);
        project.Mount(*GetAssetManager());
    }

    void ProfileField(int count)
    {
        const auto checks = LuaEngine::PreviewChecks();
        const auto baseline = LuaEngine::LiveStates();
        profile = std::make_unique<TrialField>();
        auto& field = *profile;
        const auto start = Clock::now();
        field.Init({this});
        const auto ready = Clock::now();
        CHECK(field.guides == count);
        auto step = [&] {
            GetActorManager()->Update(toy::SimulationStepSeconds, false);
            field.Tick(toy::SimulationStepSeconds);
        };
        for (int i = 0; i < 60; ++i) step();
        std::vector<double> times;
        times.reserve(300);
        for (int i = 0; i < 300; ++i)
        {
            const auto before = Clock::now();
            step();
            times.push_back(std::chrono::duration<double, std::micro>(Clock::now()-before).count());
        }
        std::ranges::sort(times);
        double rss = -1;
#ifdef __APPLE__
        mach_task_basic_info_data_t info{};
        mach_msg_type_number_t size = MACH_TASK_BASIC_INFO_COUNT;
        if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &size) == KERN_SUCCESS)
            rss = info.resident_size / 1048576.0;
#endif
        const auto live = LuaEngine::LiveStates() - baseline;
        std::cout << "Field profile npc=" << count << " lua=" << live
                  << " init_ms=" << std::chrono::duration<double, std::milli>(ready-start).count()
                  << " median_us=" << times[150] << " p95_us=" << times[284]
                  << " rss_MiB=" << rss << " polls=" << LuaEngine::PreviewChecks()-checks << std::endl;
        // Two Lua states per Master/Noriko and three per spawned enemy, plus TrialGuide.
        CHECK(live == count + 4 + field.enemyCount * 3);
        profileChecks = checks;
        frame = 0;
    }

    void FinishProfile()
    {
        CHECK(intervals.size() >= 120);
        intervals.resize(120);
        std::ranges::sort(intervals);
        std::cout << "Field frames npc=" << profile->guides << " median_ms=" << intervals[60]
                  << " p95_ms=" << intervals[113] << std::endl;
        GetRenderer()->WaitIdle();
        profile->Unload();
        profile.reset();
        CHECK(LuaEngine::PreviewChecks() == profileChecks);
    }

    void InitGame() override
    {
#if TOY_ENABLE_OPENGL
        // Automated smoke runs do not need a display refresh to advance.
        if (SDL_GL_GetCurrentContext()) GetRenderer()->SetVSync(false);
#endif
        int count;
        if (std::ifstream(".workflow-profile") >> count) return ProfileField(count);
        if (writing)
        {
            // Exercise the shipped entry points and their require chains before creating fixtures.
            for (auto path : {"OniTaiji/Assets/Scripts/Watch.lua", "OniTaiji/Assets/Scripts/ShyNPC.lua",
                              "StarRelay/Assets/Scripts/Welcome.lua"})
            {
                LuaEngine engine;
                if (!engine.LoadFile(fs::path("Game") / path)) throw std::runtime_error(engine.LastError());
            }
            SaveCopies();
        }
        const auto hero = Open(oni, "TrialHero"), npc = Open(oni, "TrialGuide");
        for (const auto* data : {&hero, &npc})
        {
            std::ifstream file(data->id + ".expected");
            CHECK(file && CharacterJson(*data) == std::string(std::istreambuf_iterator<char>(file), {}));
        }
        if (writing) CheckSharedModule(*this, npc, hero);
        std::string previewState;
        const auto start = Clock::now();
        {
            const auto luaBefore = LuaEngine::LiveStates();
            RuntimePreview player(*this, oni, hero, rt::ReadDefinition(oni.game / "Studio/StateGraphs/Player.json"),
                                  hero, Vector3(0,0,5));
            CHECK(LuaEngine::LiveStates() == luaBefore);
            BehaviorTest guide(*this, npc, Vector3(0, 0, 5), hero);
            player.SetPaused(true);
            const auto heal = toy::InputState::FromPressed({toy::Button::L2, toy::Button::X});
            player.ProcessInput(heal);
            player.Update(1);
            CHECK(player.Actions().Active().empty());
            player.Step();
            player.ProcessInput(heal);
            player.ProcessInput(heal);
            player.Update(1);
            CHECK(player.Actions().Active().size() == 1);
            const auto elapsed = player.Machine().Elapsed();
            player.Update(2);
            CHECK(player.Machine().Elapsed() == elapsed);
            previewState = player.Machine().Current();
            guide.Update(.016f);
            guide.Update(.016f);
            CHECK(guide.States()->Current() == "Watch");
            auto* lua = dynamic_cast<LuaBehavior*>(guide.States()->Behavior());
            CHECK(lua && lua->IsReady());
            // At distance 5, only the saved override (4) differs from Watch.lua's default (8).
            const auto fields = lua->InspectSelf();
            CHECK(std::ranges::find(fields, std::pair<std::string, std::string>{"state", "Waiting"}) != fields.end());
            guide.MoveTarget(Vector3(0, 0, 9));
            guide.Update(.016f);
            guide.Update(.016f);
            CHECK(guide.States()->Current() == "Roam");
        }
        CheckSavedBehavior(*this, oni, writing);
        Switch(relay);
        CheckSavedBehavior(*this, relay, writing);
        {
            const auto other = Open(relay, "Toby");
            CHECK(!rt::CharacterRegistry::ForProject(relay.game, other).behaviors.contains("OniTaiji.Field"));
        }
        const auto deliveryStart = Clock::now();
        CheckDelivery(*this);
        const auto deliveryTime = Clock::now() - deliveryStart;
        Switch(oni);
        CheckSavedBehavior(*this, oni, false);
        const auto& back = CharacterStateRegistry::ForAssets(GetAssetManager()->ResolvePath(toy::Mount::Assets, {}));
        CHECK(!back.behaviors.Entries().contains("StarRelay.Welcome"));
        CHECK(!back.conditions.Entries().contains("StarRelay.InDeliveryRange"));
        CHECK(!Published("OniTaiji", "fireBall") && !Published("OniTaiji", "watchCourier"));
        CHECK(CharacterJson(Open(oni, hero.id)) == CharacterJson(hero));
        std::cout << "preview and project switch ms " << std::chrono::duration<double, std::milli>(Clock::now()-start-deliveryTime).count() << '\n';
        if (writing) return;
        const auto polls = LuaEngine::PreviewChecks();
        TrialField field;
        const auto init = Clock::now();
        field.Init({this});
        CHECK(field.guides == 1 && field.mPlayer && field.PlayerRuntime());
        const auto ready = Clock::now();
        for (int i = 0; i < 120; ++i) field.Tick(1.f / 60);
        std::cout << "Field init ms " << std::chrono::duration<double, std::milli>(ready-init).count()
                  << " mean Tick us " << std::chrono::duration<double, std::micro>(Clock::now()-ready).count()/120 << '\n';
        CHECK(field.fighters.size() == 4);
        for (int i = 0; i < 40; ++i) GetActorManager()->Update(toy::SimulationStepSeconds, false);
        field.Tick(toy::SimulationStepSeconds);
        for (auto& [id, agent] : field.fighters)
        {
            if (id != "TrialFollower")
            {
                auto* actor = dynamic_cast<rt::CharacterRuntime*>(agent);
                CHECK(actor && actor->Machine().Elapsed() > 0 && actor->GetBehavior()->Diagnostic().empty());
            }
            else
            {
                CHECK(!agent->States()->HasStates());
                CHECK(agent->States()->Elapsed() > 0);
            }
        }
        field.ProcessInput(toy::InputState::FromPressed({toy::Button::L2, toy::Button::X}));
        CHECK(field.mMagic.lock()->pool.Value() == 75);
        field.Tick(toy::SimulationStepSeconds);
        CHECK(field.PlayerRuntime()->Machine().Current() == previewState);
        CHECK(field.mMagic.lock()->pool.Value() > 75 && field.mMagic.lock()->pool.Value() < 76);
        CHECK(field.mMagic.lock()->cooldown.Progress() > 0);
        field.Unload();
        CHECK(LuaEngine::PreviewChecks() == polls);
    }
};
} // namespace

int CharacterWorkflow(bool writing)
{
    CHECK(fs::exists(".workflow-scratch"));
    Workflow app(writing);
    if (!app.Initialize()) return 1;
    if (app.profile)
    {
        app.RunLoop();
        app.FinishProfile();
    }
    else if (writing)
    {
        app.RunLoop();
        CHECK(app.frame > 0);
    }
    app.Shutdown();
    std::cout << "Character workflow passed\n";
    return 0;
}
