#include "KitGameplay/Projectile/ProjectileJson.h"
#include "KitGameplay/Projectile/ProjectileResolver.h"
#include <fstream>
#include "KitGameplay/Projectile/ProjectileDocument.h"
#include "KitGameplay/Projectile/ProjectileCreateInfo.h"
#include "KitGameplay/Projectile/Projectile.h"
#include "KitScript/LuaEngine.h"
#include "KitGameplay/Projectile/ProjectileGroup.h"
#include "KitCore/Application/KitStateMachine.h"
#include "TestSupport.h"
#include "KitCharacter/MakeAgent.h"
#include "KitCharacter/Control/PlayerControls.h"
#include "KitCharacter/Actions/Combat/AttackAction.h"
#include "TestBody.h"
#include "KitScene/Layout/SceneLayoutDesc.h"
#include "KitCharacter/Behavior/PatrolRoute.h"
#include "KitGameplay/Cooldown.h"
#include "KitGameplay/TimedRound.h"
#include "KitGameplay/MovementUtil.h"
#include "KitGameplay/ResourcePool.h"
#include "KitGameplay/Projectile/ProjectileMotion.h"
#include "KitUI/Menu/MenuDesc.h"
#include "KitUI/Menu/PauseMenu.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "Utils/JsonHelper.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/Behavior/CombatSettings.h"
#include <cmath>
#include <type_traits>
#include "KitCharacter/Character.h"

static_assert(std::is_convertible_v<std::unique_ptr<toy::kit::Agent<toy::kit::Character>>,
                                    toy::kit::character::NPCFactory::result_type>);

namespace tests {
namespace {
using namespace toy::kit;

void AgentContracts()
{
    struct Probe : IBehavior
    {
        std::string log;
        float startX = 0;
        void OnStart(Prefab& body) override { startX = body.GetPosition().x; log += 'S'; }
        void OnUpdate(Prefab&, float) override { log += 'U'; }
        void OnInput(Prefab&, const toy::InputState&) override { log += 'I'; }
        void OnCollision(Prefab&, const CollisionEvent&) override { log += 'C'; }
    };
    toy::Application app;
    Agent<Body> empty(&app, nullptr);
    CHECK(!empty.GetBehavior());
    empty.ProcessInput({});
    empty.Update(.1f);
    empty.GetBody().OnCollision().Emit({});

    auto behavior = std::make_unique<Probe>();
    auto* probe = behavior.get();
    Agent<Body> agent(&app, AgentPlacement{Vector3(7, 0, 0)}, std::move(behavior));
    CHECK(agent.GetBehavior() == probe && probe->startX == 7);
    auto frame = [&] {
        agent.ProcessInput({});
        agent.Update(.1f);
        agent.GetBody().OnCollision().Emit({});
    };
    frame();
    CHECK(probe->log == "SIUC");
    auto stopped = std::make_unique<Probe>();
    auto* recorder = stopped.get();
    Agent<Body> other(&app, std::move(stopped));
    other.Stop();
    other.ProcessInput({});
    other.Update(.1f);
    other.GetBody().OnCollision().Emit({});
    CHECK(recorder->log == "S");

    agent.GetBody().Despawn();
    frame();
    CHECK(probe->log == "SIUC");
}

void StateMachineContracts()
{
    KitStateMachine<int> fsm;
    std::string log;
    fsm.Register(0, [&](float) {
        CHECK(fsm.IsEnterFrame() && fsm.GetTimer() == .25f);
        log += 'U';
        fsm.To(1);
        fsm.To(2);
    }, [&] { CHECK(fsm.GetTimer() == 0); log += 'E'; }, [&] { log += 'X'; });
    fsm.Register(1, [&](float) { log += '!'; });
    fsm.Register(2, [&](float) { log += fsm.IsEnterFrame() ? 'A' : 'B'; },
                 [&] { CHECK(fsm.GetTimer() == 0); log += 'N'; });
    fsm.Start(0);
    CHECK(log == "E");
    fsm.Update(.25f);
    CHECK(log == "EU" && fsm.GetState() == 0);
    fsm.Update(.25f);
    fsm.To(2);
    fsm.Update(.25f);
    CHECK(log == "EUXNAB" && fsm.GetTimer() == .5f);

}

void PlayerControls()
{
    using toy::Button;
    using namespace toy::kit::character;
    struct Buttons
    {
        std::vector<Button> pressed;
        bool held = false;
        bool Pressed(Button b) const { return std::ranges::find(pressed, b) != pressed.end(); }
        bool Down(Button b) const { return b == Button::L2 && held; }
    };
    struct Player
    {
        bool locked = true, stopped = false, defeated = false, once = false;
        bool moving = true, movable = true;
        int jumps = 0, previous = 0, next = 0;
        float velocity = 0;
        int clip = -1;
        bool IsDefeated() const { return defeated; }
        bool IsMovable() const { return movable && !stopped && !defeated; }
        bool IsHitStopping() const { return stopped; }
        bool IsPlayingAnimationOnce() const { return once; }
        bool IsMoving() const { return moving; }
        bool IsTargetLocked() const { return locked; }
        float GetVerticalVelocity() const { return velocity; }
        void Jump() { ++jumps; velocity = 1; }
        float fade{};
        const Player* MotionPlayer() const { return this; }
        bool IsLooping() const { return !once; }
        int CurrentClip() const { return clip; }
        void CrossFadeAnimation(int id, float seconds)
        {
            clip = id;
            fade = seconds;
        }
        void PlayAnimation(int id)
        {
            clip = id;
            fade = 0.f;
        }
        void PlayAnimationOnce(int id, int) { clip = id; }
        void SetAnimationSpeed(float) {}
        void ReleaseTarget() { locked = false; }
        void TryLockOnTarget() { locked = true; }
        void SelectPrevTarget() { ++previous; locked = true; }
        void SelectNextTarget() { ++next; locked = true; }
    } body;
    ResolvedMotions motions{.idle = 1, .battleIdle = 5, .run = 2, .jump = 3, .lockOnMove = 4};
    const toy::kit::PlayerControlDesc control{.battleIdleBlendSec = 0.23f, .idleBlendSec = 0.37f};
    toy::kit::runtime::AttackSpec attackSpec{.clip = 6, .idle = motions.idle};
    CHECK(attackSpec.ReturnClip(true) == motions.idle);
    attackSpec.battleIdle = motions.battleIdle;
    CHECK(attackSpec.ReturnClip(true) == motions.battleIdle);
    CHECK(attackSpec.ReturnClip(false) == motions.idle);
    body.moving = false;
    body.clip = motions.idle;
    StandardPlayerInput(body, Buttons{}, motions, control, [] { return false; });
    CHECK(body.clip == motions.battleIdle && body.fade == 0.23f);
    StandardPlayerInput(body, Buttons{}, motions, control, [] { return false; });
    CHECK(body.fade == 0.23f);
    StandardPlayerInput(body, Buttons{{Button::B}}, motions, control, [] { return false; });
    CHECK(body.clip == motions.idle && body.fade == 0.37f);
    body.moving = true;
    body.locked = true;
    int actions = 0;
    auto action = [&] { ++actions; return true; };
    const Buttons b{{Button::B}}, attack{{Button::B}, true};
    StandardPlayerInput(body, attack, motions, control, [] { return false; });
    CHECK(!body.locked && body.clip == motions.run && body.fade == 0.f);
    body.locked = true;
    body.stopped = true;
    StandardPlayerInput(body, b, motions, control, action);
    CHECK(!body.locked && actions == 0);
    body.stopped = false;
    StandardPlayerInput(body, Buttons{{Button::R1, Button::A}}, motions, control, action);
    CHECK(body.locked && body.clip == motions.jump && actions == 0);
    body.velocity = 0;
    StandardPlayerInput(body, Buttons{}, motions, control, action);
    CHECK(actions == 1 && body.clip == motions.jump); // 独自技の開始後に移動で上書きしない
    body.defeated = true;
    StandardPlayerInput(body, b, motions, control, action);
    CHECK(body.locked && actions == 1);
}

void PatrolDestinations()
{
    toy::Application app;
    Body body(app);
    SceneLayoutDesc scene;
    scene.markers = {{"Z", Vector3(1,0,0)}, {"Other", Vector3(9,0,9)}, {"A", Vector3(2,0,0)}};
    scene.markers[0].group = scene.markers[2].group = "Town";
    scene.markers[0].wait = 1.f;
    bool arrived = false;
    std::vector<float> targets;
    PatrolRoute patrol(scene, "Town", [&](Prefab&, const Vector3& goal, float) {
        targets.push_back(goal.x);
        return arrived;
    }, 3, 1);
    const auto initial = body.GetPosition();
    patrol.Advance(body, .1f);
    patrol.Advance(body, 60.f); // 移動側が到着を通知しなければ同じ地点を維持
    CHECK(targets.size() == 2 && targets.back() == 1);
    arrived = true;
    patrol.Advance(body, .1f);
    CHECK(patrol.Waiting() && body.playing == 1);
    patrol.Advance(body, .5f);
    CHECK(targets.size() == 3);
    patrol.Advance(body, .6f);
    CHECK(targets.size() == 4 && targets.back() == 2 && body.playing == 3);
    patrol.Advance(body, .1f);
    CHECK(targets.back() == 1 && body.GetPosition() == initial);
}

void RoundTiming()
{
    TimedRound round(5);
    round.Update(2);
    round.Clear();
    CHECK(!round.Finished() && round.Remaining() == 5);
    round.Start();
    round.Update(2);
    round.Start();
    round.Penalize(-1);
    round.Update(NAN);
    round.Penalize(3);
    round.Clear();
    CHECK(round.Status() == TimedRound::State::TimedOut && round.Elapsed() == 2);
    round.Reset();
    round.Start();
    round.Update(1);
    round.Penalize(2);
    round.Clear();
    round.Update(5);
    round.Penalize(4);
    CHECK(round.Status() == TimedRound::State::Cleared && round.ScoreTime() == 3);
    round.Reset();
    round.Start();
    round.Update(6);
    CHECK(round.Finished() && round.Remaining() == 0);
}

void MagicResources()
{
    ResourcePool mp(30);
    CHECK(NearXZ(Vector3::Zero, Vector3(3, 99, 4), 5));
    CHECK(!NearXZ(Vector3::Zero, Vector3::Zero, -1));
    Cooldown timer;
    auto cast = [&](float cost, float seconds) {
        if (!timer.IsReady() || !mp.TryConsume(cost))
        {
            return false;
        }
        timer.Start(seconds);
        return true;
    };
    CHECK(timer.Progress() == 1.f && !mp.TryConsume(-1));
    CHECK(cast(10, 2) && timer.Progress() == 0.f);
    CHECK(!cast(5, 4) && mp.Value() == 20);
    timer.Update(1);
    CHECK(timer.Progress() == .5f && !timer.IsReady());
    timer.Update(2);
    CHECK(!cast(25, 4) && timer.IsReady() && mp.Value() == 20);
    mp.Restore(100);
    CHECK(mp.Value() == mp.Max() && cast(30, 4) && mp.Value() == 0);
    timer.Update(1);
    CHECK(timer.Progress() == .25f);
    timer.Start(0);
    CHECK(timer.Progress() == 1 && timer.IsReady());
    for (int seconds : {2, 5, 7})
    {
        timer.Start(float(seconds));
        CHECK(timer.IsActive() && timer.Progress() == 0);
        timer.Update(0);
        timer.Update(-1);
        CHECK(timer.Progress() == 0);
        for (int i = 1; i < seconds * 60; ++i)
        {
            timer.Update(1.f / 60);
            CHECK(timer.IsActive() && timer.Progress() < 1);
        }
        timer.Update(1.f / 60);
        CHECK(timer.IsReady() && timer.Progress() == 1);
    }
    timer.Start(1);
    timer.Update(.5f);
    timer.Update(std::nextafter(.5f, 0.f));
    CHECK(timer.IsActive() && timer.Progress() < 1);
    timer.Update(1);
    CHECK(timer.IsReady() && !timer.IsActive());
}

void ProjectilePrefabHit()
{
    ProjectileCreateInfo info;
    info.colliderHalfSize = .5f;
    info.colliderFlags = toy::C_PLAYER_TEAM | toy::C_HITBOX;
    info.hitParameters = {{"damage", 7}, {"fire", 2}};
    // 弾を二つの標的の前・間・後に作る。接触順は常に後から生成した標的が先。
    for (int shotIndex = 0; shotIndex <= 2; ++shotIndex)
    {
        toy::Application app;
        std::unique_ptr<Projectile> shot;
        std::vector<std::unique_ptr<Body>> targets;
        for (int i = 0; i < 3; ++i)
        {
            if (i == shotIndex) shot = std::make_unique<Projectile>(&app, info);
            else targets.push_back(std::make_unique<Body>(app));
        }
        auto* second = targets.front()->AddTarget(0, 0);
        auto* first = targets.back()->AddTarget(0, 0);
        Body ally(app), defeated(app);
        auto* friendly = ally.AddCollider(0, toy::C_PLAYER_TEAM | toy::C_HURTBOX);
        auto* dead = defeated.AddTarget(0, 0);
        defeated.defeated = true;
        auto* attack = shot->GetActorHandle().Resolve()->GetComponent<toy::ColliderComponent>();
        bool notified{};
        targets.front()->OnCollision().Connect([&](const CollisionEvent& event)
        {
            CHECK(event.self == second && event.other == attack);
            notified = true;
        });
        int received = 0;
        targets.back()->OnAttackReceived().Connect([&](const AttackReceivedEvent& hit) {
            CHECK(shot->HasHitHurtbox() && !attack->GetEnabled());
            CHECK(hit.attacker == attack->GetOwner() && hit.parameters == info.hitParameters);
            ++received;
            shot->OnCollision().Emit({second}); // 通知中の再入でも対象を増やさない。
        });
        targets.front()->OnAttackReceived().Connect([](const auto&) { CHECK(false); });
        app.GetActorManager()->Update(.016f, false);
        for (auto* target : {friendly, dead, first, second})
        {
            attack->Collided(target);
            target->Collided(attack);
        }
        app.GetActorManager()->Update(.016f, false);
        app.GetActorManager()->Update(.016f, false);
        if (shotIndex == 2)
        {
            CHECK(notified);
        }
        CHECK(received == 1 && targets.back()->hits.size() == 1);
        CHECK(targets.back()->hits.front() == info.hitParameters);
        CHECK(targets.front()->hits.empty() && ally.hits.empty() && defeated.hits.empty());
    }
}

void ProjectileLuaIsolation()
{
    const int baseline = LuaEngine::LiveStates();
    ProjectileAsset asset;
    asset.desc.individualScript = "Probe.lua";
    asset.individualSource = R"lua(
        local count = 0
        return {n=0, onTick=function(self, ctx)
            count = count + 1
            self.n = self.n + 1
            total = (total or 0) + 1
            assert(count == self.n and total == count and _G.total == count)
            if ctx.hasTarget then error("shot failed") end
            if count == 1 then return "Straight" end
            return "Home"
        end}
    )lua";
    std::vector<ProjectileBehavior> shots;
    for (int i = 0; i < MaxProjectileCount; ++i)
        shots.push_back(MakeProjectileBehavior(asset));
    CHECK(LuaEngine::LiveStates() == baseline + 1);
    for (auto& shot : shots) CHECK(shot({}) == "Straight");
    bool failed = false;
    try { shots.front()({.hasTarget = true}); }
    catch (const std::runtime_error& e) { failed = std::string_view(e.what()).find("shot failed") != std::string_view::npos; }
    CHECK(failed);
    shots.front() = {};
    CHECK(shots.back()({}) == "Home");
    // 編集後は別のプログラムを作り、飛行中の弾は旧コードを使い続ける。
    asset.individualSource = "return {onTick=function() return 'Stop' end}";
    auto edited = MakeProjectileBehavior(asset);
    CHECK(edited({}) == "Stop" && shots.back()({}) == "Home");
    CHECK(LuaEngine::LiveStates() == baseline + 2);
    shots.clear();
    edited = {};
    CHECK(LuaEngine::LiveStates() == baseline);

    const std::string source = R"lua(
        assert(_G == _ENV and _G.marker == nil)
        marker = true
        assert(string.marker == nil and table.marker == nil and math.marker == nil)
        string.marker, table.marker, math.marker = true, true, true
        assert(string.upper("test") == "TEST" and math.floor(1.5) == 1)
        math.randomseed(123)
        return {onTick=function() return tostring(math.random()) end}
    )lua";
    auto a = LuaProjectileBehavior(source);
    auto b = LuaProjectileBehavior(source);
    CHECK(a({}) == b({}));
    CHECK(a({}) == b({}));
}

void ProjectileFlight()
{
    toy::Application app;
    const auto dir = std::filesystem::temp_directory_path() / ("Flight_" + std::to_string(SDL_GetTicksNS()));
    const DefinitionPaths paths(dir, {dir, {{DefinitionPaths::Projectiles, "Data/Weapons/Spells"},
                                            {DefinitionPaths::ProjectileScripts, "Code/Flight"}}});
    const auto file = paths.Resolve(DefinitionPaths::Projectile("Test"));
    ProjectileDesc config;
    CHECK(std::abs(config.LifeTime() - 1.8f) < .00001f);
    config.particle = "FireBall";
    const auto misplaced = dir / "Projectiles/Test.json";
    try { SaveProjectile(paths, misplaced, config); CHECK(false); }
    catch (const std::runtime_error&) {}
    CHECK(!std::filesystem::exists(misplaced.parent_path()));
    SaveProjectile(paths, file, config, {});
    const auto original = ReadProjectile(file);
    CHECK(original == config);
    config.orbit = OrbitDesc{};
    bool rejected = false;
    try { SaveProjectile(paths, file, config, &original); }
    catch (const std::invalid_argument&) { rejected = true; }
    CHECK(rejected);
    config.motion.chargeSec = 0;
    config.individualScript = "Home.lua";
    config.groupScript = "Release.lua";
    config.orbit = OrbitDesc{257, 3.5f, 2.25f, .125f, -45, 135, true};
    config.impact = ProjectileImpactDesc{.25f, 9, false, .8f, "Burst", .4f, "Definitions/SE/Ping.wav", .75f};
    config.motion.speed = 7.75f;
    config.motion.homingRate = 2.125f;
    config.flightSec = 8.5f;
    config.Validate();
    CHECK(ParseProjectile(ProjectileJson(config)) == config);
    auto invalidOrbit = config;
    invalidOrbit.orbit->radius = 0;
    rejected = false;
    try { invalidOrbit.Validate(); } catch (const std::invalid_argument&) { rejected = true; }
    CHECK(rejected);
    std::filesystem::create_directories(dir / "Code/Flight");
    const auto home = paths.ProjectileScript(config.individualScript);
    std::ofstream(home) << "return {onTick=function(self,ctx) return 'Home' end}";
    std::ofstream(paths.ProjectileScript(config.groupScript)) << "return {onTick=function(self,ctx) return 'Release' end}";
    SaveProjectile(paths, file, config, &original);
    toy::kit::runtime::LuaSourceCache sources;
    auto saved = toy::kit::runtime::ResolveProjectile(paths, file, sources);
    {
        const auto other = paths.Resolve(DefinitionPaths::Projectile("Shared"));
        SaveProjectile(paths, other, config);
        const auto updated = saved.individualSource + "\n-- changed";
        std::ofstream(home) << updated;
        CHECK(toy::kit::runtime::ResolveProjectile(paths, other, sources) == saved);
        sources.Clear();
        CHECK(toy::kit::runtime::ResolveProjectile(paths, other, sources).individualSource == updated);
        sources.Clear();
        std::filesystem::remove(home);
        auto missing = [&] {
            try { toy::kit::runtime::ResolveProjectile(paths, other, sources); }
            catch (const std::runtime_error&) { return true; }
            return false;
        };
        CHECK(missing());
        std::ofstream(home) << saved.individualSource;
        CHECK(missing());
        sources.Clear();
        CHECK(toy::kit::runtime::ResolveProjectile(paths, other, sources) == saved);
        std::filesystem::remove(other);
    }
    CHECK(saved.desc.impact == config.impact);
    CHECK(ProjectileJson(saved.desc) == ProjectileJson(config));
    {
        namespace fs = std::filesystem;
        ProjectileDocument document;
        auto edit = document.Open(paths, file);
        CHECK(!document.Dirty(edit));
        edit.individualSource += "\n-- edited";
        const auto copy = paths.Resolve(DefinitionPaths::Projectile("Copy"));
        std::ofstream(copy) << "occupied";
        bool blocked = false;
        try { document.Save(paths, copy, edit); }
        catch (const std::runtime_error&) { blocked = true; }
        CHECK(blocked && document.File() == file && document.Dirty(edit));
        CHECK(!fs::exists(paths.ProjectileScript("CopyIndividual.lua")));
        CHECK(!fs::exists(paths.ProjectileScript("CopyGroup.lua")));
        CHECK(toy::kit::runtime::ResolveProjectile(paths, file) == saved);
        fs::remove(copy);
        const auto created = document.Save(paths, copy, edit);
        CHECK(created.size() == 2 && !document.Dirty(edit));
        CHECK(toy::kit::runtime::ResolveProjectile(paths, copy) == edit && toy::kit::runtime::ResolveProjectile(paths, file) == saved);

        const auto external = edit.individualSource + "\n-- external";
        std::ofstream(paths.ProjectileScript(edit.desc.individualScript), std::ios::binary) << external;
        edit.groupSource += "\n-- local";
        blocked = false;
        try { document.Save(paths, copy, edit); }
        catch (const std::runtime_error&) { blocked = true; }
        CHECK(blocked && document.Dirty(edit));
        CHECK(toy::kit::runtime::ResolveProjectile(paths, copy).individualSource == external);
        CHECK(toy::kit::runtime::ResolveProjectile(paths, copy).groupSource == saved.groupSource);
        CHECK(document.AcceptScript(edit, edit.desc.individualScript, external) == ProjectileDocument::Update::Accepted);
        const auto changed = document.Save(paths, copy, edit);
        CHECK(changed.size() == 1 && changed.contains("CopyGroup.lua"));
        CHECK(toy::kit::runtime::ResolveProjectile(paths, copy) == edit && !document.Dirty(edit));
    }
    const auto json = nlohmann::json::parse(ProjectileJson(config));
    CHECK(json.at("format") == "ToyKit.Projectile.1" && json.at("motion").at("speed") == 7.75f);
    CHECK(json.at("groupScript") == "Release.lua" && json.at("individualScript") == "Home.lua");
    CHECK(!json.contains("speed") && json.dump().find("onTick") == std::string::npos);
    auto invalid = [&](auto change) {
        auto bad = json;
        change(bad);
        std::ofstream(file) << bad;
        try { toy::kit::runtime::ResolveProjectile(paths, file); }
        catch (const std::exception&) { return true; }
        return false;
    };
    CHECK(invalid([](auto& j) { j["format"] = "ToyKit.Flight.1"; }));
    CHECK(invalid([](auto& j) { j["speed"] = 5; }));
    CHECK(invalid([](auto& j) { j["impact"]["damage"] = 2.5; }));
    CHECK(invalid([](auto& j) { j["impact"]["colliderHalfSize"] = 0; }));
    CHECK(invalid([](auto& j) { j["impact"]["lingerSec"] = -1; }));
    CHECK(invalid([](auto& j) { j["impact"]["hitSE"] = "Definitions/SE/../file"; }));
    CHECK(invalid([](auto& j) { j["impact"]["hitSE"] = "Assets/SE//Hit.wav"; }));
    CHECK(invalid([](auto& j) { j["impact"]["hitSE"] = "ToyKit/SE/."; }));
    CHECK(invalid([](auto& j) { j["impact"]["hitSE"] = "Other/SE/Hit.wav"; }));
    CHECK(invalid([](auto& j) { j["impact"]["volume"] = 1.1; }));
    CHECK(invalid([](auto& j) { j["impact"]["typo"] = 1; }));
    CHECK(invalid([](auto& j) { j["individualLua"] = "function onTick() end"; }));
    CHECK(invalid([](auto& j) { j["groupLua"] = "function onTick() end"; }));
    CHECK(invalid([](auto& j) { j["motion"]["speed"] = true; }));
    CHECK(invalid([](auto& j) { j["orbit"]["radius"] = true; }));
    CHECK(invalid([](auto& j) { j["orbit"]["count"] = MaxProjectileCount + 1; }));
    CHECK(invalid([](auto& j) { j.erase("particle"); }));
    CHECK(invalid([](auto& j) { j.erase("orbit"); }));
    CHECK(invalid([](auto& j) { j["groupScript"] = "../Release.lua"; }));
    CHECK(invalid([](auto& j) { j["individualScript"] = "Missing.lua"; }));
    std::ofstream(home) << "function onTick(t) return 'Home' end";
    CHECK(invalid([](auto&) {}));
    GroupBehavior spiral({.count = 1, .radius = 2, .startDeg = 90, .startHeight = 5}, 0,
        [](const FlightContext& ctx) {
            CHECK(ctx.orbit);
            *ctx.orbit = {-480.f, -2.5f};
            return "Orbit";
        });
    spiral.Tick(.75f);
    CHECK((spiral.Slot(0).offset - Vector3(0, 3.125f, 2)).LengthSq() < .00001f);
    auto group = MakeGroupBehavior(saved);
    group.Tick(.125f);
    CHECK(group.Slot(0).release && MakeProjectileBehavior(saved)({}) == "Home");
    std::filesystem::remove_all(dir);
    Body target(app), other(app);
    auto* locked = target.AddCollider(10, toy::C_ENEMY_TEAM);
    auto* swapped = other.AddCollider(-10, toy::C_ENEMY_TEAM);
    auto script = LuaProjectileBehavior(R"(
        return {onTick=function(self, ctx)
            local t = ctx.elapsed
            if t < .25 then return "Straight" end
            if t < .5 then return "Stop" end
            return "Home"
        end}
    )");
    ProjectileBehavior native = [](const FlightContext& ctx) {
        return ctx.elapsed < .25f ? "Straight" : ctx.elapsed < .5f ? "Stop" : "Home";
    };
    for (const auto& behavior : {native, script})
    {
        ProjectileMotion flight(Vector3::UnitZ, {.speed = 4, .homingRate = 4}, locked);
        flight.SetBehavior(behavior);
        auto p = flight.Advance(Vector3::Zero, .25f, locked);
        CHECK(p == Vector3::UnitZ);
        CHECK(flight.Advance(p, .25f, locked) == p);
        const auto heading = flight.StepDisplacement(p, .25f, locked);
        CHECK(heading.x > .9f && heading.z < 0);
        CHECK(flight.StepDisplacement(p + heading, .25f, swapped) == heading);
        CHECK(flight.StepDisplacement(p + heading * 2, .25f) == heading);
    }
    ProjectileMotion straight(Vector3(0, 0, 2), {.speed = 10}, locked);
    CHECK(straight.Advance(Vector3::Zero, .5f, locked) == Vector3(0, 0, 5));
    ProjectileMotion motion(Vector3::UnitZ, {.speed = 4, .chargeSec = .5f, .homingRate = 2}, locked);
    Vector3 pos = motion.Advance(Vector3::Zero, .25f, locked);
    CHECK(motion.IsCharging() && pos == Vector3::Zero);
    pos = motion.Advance(pos, .25f, swapped);
    CHECK(!motion.IsCharging() && pos == Vector3::Zero);
    // 発射待ちの間に向き直った方向を、対象変更と解除でも維持する。
    pos = motion.Advance(pos, .5f, swapped);
    CHECK(pos == Vector3(2, 0, 0));
    pos = motion.Advance(pos, .5f);
    CHECK(pos == Vector3(4, 0, 0));
    locked->GetBoundingVolume()->GetOBB()->pos = Vector3(4, 0, 10);
    const auto step = motion.Advance(pos, .25f, locked) - pos;
    CHECK(step.x > 0 && step.z > 0 && std::abs(step.LengthSq() - 1.f) < .0001f);
}

void ConfirmedMenu()
{
    CHECK(ValidMenuItems({{.label = "Back", .action = MenuActionType::Close}}));
    CHECK(!ValidMenuItems({{.label = "Child", .action = MenuActionType::OpenMenu}}));
    CHECK(!ValidMenuItems({}));
    CHECK(!ValidMenuItems({{"", "use"}}));
    CHECK(!ValidMenuItems({{"Potion", ""}}));
    CHECK(ValidMenuItems({{"Potion", "use"}, {"Bag", "open", false}}));

    struct Dialog
    {
        std::function<void(bool)> result;
        void Show(const std::string& question, std::function<void(bool)> callback)
        {
            CHECK(question == "Move?");
            result = std::move(callback);
        }
    } dialog;
    int moves = 0;
    auto item = ConfirmedPauseItem(dialog, "Move", "Move?", [&] { ++moves; });
    CHECK(item.label == "Move" && !item.closeMenu);
    item.onSelect();
    dialog.result(false);
    CHECK(moves == 0);
    item.onSelect();
    dialog.result(true);
    CHECK(moves == 1);
}

} // namespace

void RunBehaviorTests()
{
    AgentContracts();
    StateMachineContracts();
    PlayerControls();
    PatrolDestinations();
    RoundTiming();
    MagicResources();
    ProjectilePrefabHit();
    ProjectileLuaIsolation();
    ProjectileFlight();
    ConfirmedMenu();
}
} // namespace tests
