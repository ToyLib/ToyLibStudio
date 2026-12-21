#include "TestSupport.h"
#include "KitCharacter/Control/PlayerControls.h"
#include "TestBody.h"
#include "KitScript/LuaBehavior.h"
#include "KitScene/SceneLayoutDesc.h"
#include "KitBehavior/Presets/PatrolBehavior.h"
#include "KitBehavior/Presets/FollowBehavior.h"
#include "KitBehavior/Presets/GuardBehavior.h"
#include "KitBehavior/Presets/WanderBehavior.h"
#include "KitGameplay/Cooldown.h"
#include "KitGameplay/TimedRound.h"
#include "KitGameplay/MovementUtil.h"
#include "KitGameplay/ResourcePool.h"
#include "KitProjectile/ProjectileMotion.h"
#include "KitUI/PauseMenu.h"
#include "KitBehavior/Actions/ChaseAction.h"
#include "KitCharacter/CharacterFile.h"
#include "Utils/JsonHelper.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/Behavior/CombatBehavior.h"
#include "KitBehavior/Presets/FleeBehavior.h"
#include "KitBehavior/Presets/ChaseBehavior.h"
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

    toy::Application app;
    Body body(app);
    for (float chance : {0.f, 1.f})
    {
        CompositeBehavior<int> behavior(0);
        for (int i = 0; i < 3; ++i)
        {
            behavior.AddAction(i, std::make_unique<IAction>());
        }
        int rolls = 0, lateChecks = 0;
        behavior.AddChoice(0, 1, 2, [](const ActionContext&) { return true; },
                           [&](const ActionContext&) { ++rolls; return chance; });
        behavior.AddTransition(0, 1, [&](const ActionContext&) { ++lateChecks; return true; });
        behavior.OnStart(body);
        behavior.OnUpdate(body, .25f);
        CHECK(behavior.GetState() == 0 && rolls == 1 && lateChecks == 0);
        behavior.OnUpdate(body, .25f);
        CHECK(behavior.GetState() == (chance == 1 ? 1 : 2) && rolls == 1);
    }
}

struct StateRecorder final : IBehavior
{
    std::string& log;
    char id;
    Signal<int>& signal;
    bool returnOnEntry = false;
    StateRecorder(std::string& events, char name, Signal<int>& notifications)
        : log(events), id(name), signal(notifications) {}
    void Record(char event) { log += id; log += event; }
    void OnStart(Prefab&) override { Record('S'); }
    void OnEnter(AgentContext& ctx) override
    {
        CHECK(ctx.Elapsed() == 0 && ctx.State().front() == id);
        CHECK(ctx.HomePosition().x == 7);
        Record('E');
        ctx.Listen(signal, [this](int) { Record('N'); });
        if (returnOnEntry)
        {
            CHECK(ctx.RequestState("Field"));
        }
    }
    void OnExit(AgentContext& ctx) override
    {
        CHECK(ctx.State().front() == id);
        Record('X');
    }
    void OnUpdate(Prefab&, float) override { Record('U'); }
    void OnInput(Prefab&, const toy::InputState&) override { Record('I'); }
    void OnCollision(Prefab&, const CollisionEvent&) override { Record('C'); }
};

void AgentStateLifecycle()
{
    toy::Application app;
    Signal<int> signal;
    std::string log;
    {
        AgentStateBuilder states("Field");
        auto field = std::make_unique<StateRecorder>(log, 'F', signal);
        auto battle = std::make_unique<StateRecorder>(log, 'B', signal);
        auto* initial = field.get();
        battle->returnOnEntry = true;
        states.AddState("Battle", std::move(battle));
        states.AddState("Field", std::move(field));
        states.AddTransition("Field", "Battle", [](const AgentContext& ctx) {
            return ctx.Target() && ctx.Elapsed() >= .25f;
        }, "target");

        Agent<Body> agent(&app, AgentPlacement{Vector3(7, 0, 0)}, std::move(states));
        auto& controller = *agent.States();
        int ticks = 0;
        auto lifetime = std::make_shared<int>(0);
        std::weak_ptr<int> resident = lifetime;
        controller.Context().SetResidentUpdate([&, lifetime](float) { ++ticks; });
        lifetime.reset();
        CHECK(log == "FSFE" && agent.GetBehavior() == initial);
        CHECK(!controller.RequestState("Field") && !controller.RequestState("Missing"));
        agent.GetBody().SetPosition(Vector3::Zero);
        auto target = std::make_unique<Body>(app);
        controller.Context().SetTarget(target->GetTargetHandle());
        agent.Update(.25f);
        CHECK(controller.Current() == "Field" && controller.Pending() == "Battle");
        target.reset();
        agent.Update(.25f);
        CHECK(controller.Pending().empty() && controller.History().empty());
        CHECK(controller.Elapsed() == .5f && !controller.Context().Target());

        target = std::make_unique<Body>(app);
        controller.Context().SetTarget(target->GetTargetHandle());
        agent.Update(.25f);
        log.clear();
        agent.ProcessInput({});
        agent.GetBody().OnCollision().Emit({});
        signal.Emit(0);
        agent.Update(.25f);
        CHECK(log == "FIFCFNFXBSBEBU" && ticks == 4 && !resident.expired());
        CHECK(controller.Current() == "Battle" && controller.Pending() == "Field");
        CHECK(controller.History().size() == 1 && controller.History().back().reason == "target");
        CHECK(controller.History().back().elapsed == .75f && controller.Elapsed() == .25f);

        log.clear();
        agent.ProcessInput({});
        agent.GetBody().OnCollision().Emit({});
        signal.Emit(0);
        agent.Update(.1f);
        signal.Emit(0);
        CHECK(log == "BIBCBNBXFEFUFN");
        CHECK(agent.GetBehavior() == initial && controller.History().back().reason == "Request");
        log.clear();
        agent.Stop();
        agent.Stop();
        agent.ProcessInput({});
        agent.GetBody().OnCollision().Emit({});
        agent.Update(.5f);
        signal.Emit(0);
        CHECK(controller.IsStopped() && log == "FX" && !controller.ForceState("Battle"));
        CHECK(ticks == 5 && resident.expired());
    }
    signal.Emit(0);
    CHECK(log == "FX");
}

void AgentStateRules()
{
    toy::Application app;
    bool dead = false, global = false;
    AgentStateBuilder states("Field");
    for (auto id : {"Field", "Battle", "Dialogue", "Dead"})
    {
        states.AddState(id, std::make_unique<IBehavior>());
    }
    auto always = [](const AgentContext&) { return true; };
    states.AddTransition("Field", "Battle", always, "first");
    states.AddTransition("Field", "Dialogue", always, "second");
    states.AddGlobalTransition("Dialogue", [&](const AgentContext&) { return global; }, "talk");
    states.AddRequiredTransition("Dead", [&](const AgentContext&) { return dead; }, "death");
    Agent<Body> agent(&app, std::move(states));
    auto& controller = *agent.States();
    agent.Update(.1f);
    CHECK(controller.Pending() == "Battle");
    global = true;
    agent.Update(.1f);
    CHECK(controller.Current() == "Battle" && controller.Pending() == "Dialogue");
    CHECK(controller.RequestState("Field"));
    agent.Update(.1f);
    CHECK(controller.Current() == "Dialogue" && controller.History().back().reason == "talk");
    CHECK(controller.ForceState("Field"));
    agent.Update(.1f);
    CHECK(controller.Current() == "Field" && controller.Pending() == "Dialogue");
    CHECK(controller.ForceState("Battle"));
    agent.Update(.1f);
    CHECK(controller.Current() == "Battle" && controller.History().back().reason == "Force");
    dead = true;
    CHECK(controller.ForceState("Field"));
    agent.Update(.1f);
    CHECK(controller.Current() == "Dead" && controller.History().back().reason == "death");
    dead = global = false;
    for (int i = 0; i < 70; ++i)
    {
        CHECK(controller.ForceState(i % 2 ? "Field" : "Battle"));
        agent.Update(.1f);
    }
    CHECK(controller.History().size() == 64 && controller.History().back().to == "Field");

    auto invalid = [](auto fn) {
        try
        {
            fn();
        }
        catch (const std::invalid_argument&)
        {
            return true;
        }
        return false;
    };
    AgentStateBuilder duplicate("A");
    duplicate.AddState("A", std::make_unique<IBehavior>());
    CHECK(invalid([&] { duplicate.AddState("A", std::make_unique<IBehavior>()); }));
    CHECK(invalid([&] { duplicate.AddState("*", std::make_unique<IBehavior>()); }));
    CHECK(invalid([&] { duplicate.AddState("1Invalid", std::make_unique<IBehavior>()); }));
    CHECK(invalid([&] { Agent<Body> broken(&app, AgentStateBuilder("Missing")); }));
    duplicate.AddTransition("A", "Missing", always, "bad");
    CHECK(invalid([&] { Agent<Body> broken(&app, std::move(duplicate)); }));
}

void PlayerControls(LuaBehavior& broken)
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
        void PlayAnimation(int id) { clip = id; }
        void PlayAnimationOnce(int id, int) { clip = id; }
        void SetAnimationSpeed(float) {}
        void ReleaseTarget() { locked = false; }
        void TryLockOnTarget() { locked = true; }
        void SelectPrevTarget() { ++previous; locked = true; }
        void SelectNextTarget() { ++next; locked = true; }
    } body;
    PlayerMotions motions{.idle = 1, .run = 2, .jump = 3, .lockOnMove = 4};
    int actions = 0;
    auto action = [&] { ++actions; return true; };
    const Buttons b{{Button::B}}, attack{{Button::B}, true};
    StandardPlayerInput(body, attack, motions, [] { return false; });
    CHECK(!body.locked && body.clip == motions.run);
    body.locked = true;
    body.stopped = true;
    StandardPlayerInput(body, b, motions, action);
    CHECK(!body.locked && actions == 0);
    body.stopped = false;
    StandardPlayerInput(body, Buttons{{Button::R1, Button::A}}, motions, action);
    CHECK(body.locked && body.clip == motions.jump && actions == 0);
    body.velocity = 0;
    StandardPlayerInput(body, Buttons{}, motions, action);
    CHECK(actions == 1 && body.clip == motions.jump); // 独自技の開始後に移動で上書きしない
    body.defeated = true;
    CHECK(!broken.ReadPlayerInput(body, toy::InputState{}, motions));
    StandardPlayerInput(body, b, motions, action);
    CHECK(body.locked && actions == 1);
}

void PlayerInputContracts()
{
    toy::Application app;
    Body body(app);
    const auto root = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    {
        LuaBehavior invalid(root / "tests/fixtures/UnknownAction.lua");
        invalid.SetPlayerState("InputTest", "Battle");
        invalid.OnStart(body);
        CHECK(invalid.IsReady());
        CHECK(!invalid.ReadInput(toy::InputState{}));
        CHECK(!invalid.IsReady() && invalid.Action().empty());
        for (auto word : {"UnknownAction.lua", "Battle", "fier"})
        {
            CHECK(invalid.LastError().find(word) != std::string::npos);
        }
    }
    const auto fixture = root / "tests/fixtures/LuaCombat.lua";
    // ゲームに登録した関数でも、旧形式の self:spawnProjectile からは呼び出せない。
    LuaAPIRegistry gameAPI;
    bool fired = false;
    gameAPI.Add("spawnProjectile", {"name", "speed", "damage"}, "弾を生成する", "onFire",
                R"(self.game:spawnProjectile("FireBall", 40, 9))",
                [&](std::string, int, int) { fired = true; }, LuaAPIRegistry::Callback::Notify);
    LuaBehavior isolated(fixture, std::move(gameAPI));
    isolated.OnStart(body);
    CHECK(isolated.Call("onUnknown", {}, [](const LuaResult&) { return true; }) ==
          LuaBehavior::CallStatus::Missing);
    CHECK(isolated.IsReady());
    CHECK(isolated.Notify("onFire") && fired && isolated.IsReady());
    fired = false;
    CHECK(!isolated.Notify("onFire", {1}) && !isolated.IsReady());
    CHECK(!fired);
    CHECK(isolated.LastError().find("spawnProjectile") != std::string::npos);

    LuaBehavior broken(root / "tests/fixtures/LuaBehavior.lua");
    broken.OnStart(body);
    CHECK(broken.IsReady());
    PlayerControls(broken);
    CHECK(!broken.IsReady());
    CHECK(broken.LastError().find("test input failure") != std::string::npos);
}

void ScriptedMovement()
{
    toy::Application app;
    Body body(app);
    body.SetPosition(Vector3::Zero);
    LuaBehavior script(std::filesystem::path(__FILE__).parent_path().parent_path()
                       / "fixtures" / "LuaBehavior.lua");
    script.OnStart(body);
    CHECK(script.IsReady());
    {
        Body target(app);
        target.SetPosition(Vector3(10, 0, 0));
        script.SetTarget(target.GetTargetHandle());
        script.OnUpdate(body, 0.5f);
        CHECK(std::abs(body.GetPosition().x - 1.f) < 0.001f);
        script.OnUpdate(body, 0.5f);
        CHECK(std::abs(body.GetPosition().x - 2.25f) < 0.001f);
    }
    script.OnUpdate(body, 1.f);
    CHECK(script.IsReady());
    CHECK(std::abs(body.GetPosition().x - 2.25f) < 0.001f);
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
    PatrolBehavior patrol(scene, "Town", [&](Prefab&, const Vector3& goal, float) {
        targets.push_back(goal.x);
        return arrived;
    }, 3, 1);
    const auto initial = body.GetPosition();
    patrol.OnUpdate(body, .1f);
    patrol.OnUpdate(body, 60.f); // 移動側が到着を通知しなければ同じ地点を維持
    CHECK(targets.size() == 2 && targets.back() == 1);
    arrived = true;
    patrol.OnUpdate(body, .1f);
    CHECK(patrol.Waiting() && body.blends.back() == 1);
    patrol.OnUpdate(body, .5f);
    CHECK(targets.size() == 3);
    patrol.OnUpdate(body, .6f);
    CHECK(targets.size() == 4 && targets.back() == 2 && body.blends.back() == 3);
    patrol.OnUpdate(body, .1f);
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

void ProjectileFlight()
{
    toy::Application app;
    Body target(app), other(app);
    auto* locked = target.AddCollider(10, toy::C_ENEMY_TEAM);
    auto* swapped = other.AddCollider(-10, toy::C_ENEMY_TEAM);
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

void CombatRoutines()
{
    using namespace toy::kit::character;
    CombatBehaviorDesc desc;
    auto describe = [&] {
        return BuildCombatBehavior(desc)->Describe([](CombatState state) -> std::string {
            switch (state)
            {
            case CombatState::Idle: return "Idle";
            case CombatState::Chase: return "Chase";
            case CombatState::Wander: return "Wander";
            case CombatState::Flee: return "Flee";
            default: return "Other";
            }
        });
    };
    // 戦闘なし・徘徊なしなら待機のみ。
    CHECK(describe().size() == 1);
    desc.wanderRadius = 5.0f;
    desc.trigger = CombatTrigger::OnSight;
    auto lines = describe();
    const auto sight = std::find(lines.begin(), lines.end(), "  Idle -> Chase : sight");
    const auto wander = std::find(lines.begin(), lines.end(), "  Idle -> Wander : elapsed");
    CHECK(sight < wander && wander != lines.end());

    // 徘徊半径があっても逃走設定を優先し、被弾開始なら視認だけでは戦闘に入らない。
    desc.roaming.emplace();
    desc.trigger = CombatTrigger::OnDamage;
    lines = describe();
    CHECK(std::any_of(lines.begin(), lines.end(), [](const auto& line) { return line.starts_with("Flee ("); }));
    CHECK(std::none_of(lines.begin(), lines.end(), [](const auto& line) { return line.ends_with(" : sight"); }));
}

void ChaseStopsAtRange()
{
    toy::Application app;
    Body npc(app), target(app);
    npc.SetupSensor(90, 10, character::EnemyVisionFilter(character::EnemyTargeting::Fixed), false, 2);
    target.SetPosition(Vector3(0, 0, 5));
    target.AddCollider(0, toy::C_BODY | toy::C_PLAYER_TEAM, 5);
    ChaseBehaviorDesc desc;
    desc.chaseAnim = 1;
    desc.moveSpeed = 4;
    desc.stopRange = 4;
    ChaseBehavior chase(desc);
    chase.SetTarget(&target);
    chase.OnStart(npc);
    auto step = [&] { npc.Scan(); chase.OnUpdate(npc, 0.25f); };
    step();
    step();
    CHECK(npc.GetPosition().z == 1 && npc.blends == std::vector<int>({0, 1}));
    step();
    step();
    step();
    CHECK(npc.GetPosition().z == 1 && npc.blends == std::vector<int>({0, 1, 0}));
    target.SetPosition(Vector3(0, 0, 8));
    step();
    step();
    CHECK(npc.GetPosition().z == 2);
    // 移動後に見失い距離と同じなら追跡を継続し、超えたら次の更新で待機に戻る。
    const float lost = desc.loseDistance * desc.loseRangeMultiplier;
    target.SetPosition(Vector3(0, 0, 3 + lost));
    step();
    target.SetPosition(Vector3(0, 0, 5 + lost));
    step();
    CHECK(npc.GetPosition().z == 4 && chase.GetState() == ChaseBehavior::State::Chase);
    step();
    CHECK(chase.GetState() == ChaseBehavior::State::Idle && npc.blends.back() == 0);
}

void WanderAroundPlacement()
{
    toy::Application app;
    Body npc(app);
    const Vector3 home(12, 3, -7);
    npc.SetPosition(home);
    WanderBehaviorDesc desc;
    desc.idleDurationMin = desc.idleDurationMax = 0.5f;
    desc.walkDurationMin = desc.walkDurationMax = 1.0f;
    WanderBehavior wander(desc);
    wander.OnStart(npc);
    for (int i = 0; i < 2; ++i)
    {
        wander.OnUpdate(npc, 0.5f);
        CHECK(wander.GetState() == WanderState::Idle && npc.blends.back() == desc.idleAnim);
        wander.OnUpdate(npc, 0.5f);
        CHECK(wander.GetState() == WanderState::Wander && npc.blends.back() == desc.walkAnim);
        if (i == 0)
        {
            CHECK(std::abs(GetDistanceXZ(npc, home) - desc.radius / 2) < 0.001f);
        }
        wander.OnUpdate(npc, 0.5f);
        CHECK(std::abs(GetDistanceXZ(npc, home) - desc.radius) < 0.001f);
        CHECK(npc.GetPosition().y == home.y);
    }
}

void FollowDistances()
{
    toy::Application app;
    Body npc(app);
    auto leader = std::make_unique<Body>(app);
    FollowBehavior follow;
    follow.SetTarget(leader.get());
    follow.OnStart(npc);
    auto step = [&](float distance, float dt)
    {
        leader->SetPosition(npc.GetPosition() + Vector3(0, 5, distance));
        follow.OnUpdate(npc, dt);
    };
    step(3, 0.5f);
    step(4, 0.5f);
    CHECK(follow.GetState() == FollowState::Idle);
    step(4, 0.5f);
    CHECK(follow.GetState() == FollowState::Follow && npc.GetPosition().z == 1.5f);
    step(11.5f, 0.5f); // 歩行後に距離10
    step(11, 0.5f);
    CHECK(follow.GetState() == FollowState::CatchUp && npc.GetPosition().z == 7);
    step(10, 0.5f);
    CHECK(follow.GetState() == FollowState::CatchUp && npc.GetPosition().z == 11);
    step(6, 2);
    CHECK(follow.GetState() == FollowState::Follow && npc.GetPosition().z == 15);
    step(3, 0.5f);
    step(10, 0.5f);
    CHECK(follow.GetState() == FollowState::Idle && npc.GetPosition().z == 15);
    step(10, 0.25f);
    CHECK(follow.GetState() == FollowState::CatchUp && npc.GetPosition().z == 17);
    leader.reset();
    follow.OnUpdate(npc, 0.5f);
    follow.OnUpdate(npc, 0.5f);
    CHECK(follow.GetState() == FollowState::Idle && npc.GetPosition().z == 17);

    Body enemy(app), ally(app);
    AgentStateBuilder states("Follow");
    states.SetTarget(enemy.GetTargetHandle());
    states.AddState("Follow", std::make_unique<FollowBehavior>());
    Agent<Body> agent(&app, std::move(states));
    auto& ctx = agent.States()->Context();
    ctx.SetLeader(ally.GetTargetHandle());
    ally.SetPosition(Vector3(0, 0, 12));
    agent.Update(0.25f);
    agent.Update(0.25f);
    CHECK(agent.GetBody().GetPosition().z == 2);
    CHECK(ctx.Target() == &enemy);
}

void GuardTerritory()
{
    toy::Application app;
    Body npc(app), target(app);
    npc.SetupSensor(90, 20, character::EnemyVisionFilter(character::EnemyTargeting::Fixed), false, 2);
    target.SetPosition(Vector3(0, 0, 8));
    target.AddCollider(0, toy::C_BODY | toy::C_PLAYER_TEAM, 8);
    GuardBehaviorDesc desc;
    desc.guardRadius = 8;
    GuardBehavior guard(desc);
    guard.SetTarget(&target);
    guard.OnStart(npc);
    auto step = [&] { guard.OnUpdate(npc, 0.5f); };
    step();
    npc.Scan();
    step();
    CHECK(guard.GetState() == GuardState::Idle);
    step();
    step();
    CHECK(guard.GetState() == GuardState::Alert && npc.GetPosition().z == 0);
    step();
    CHECK(guard.GetState() == GuardState::Chase && npc.GetPosition().z == 3);
    step();
    step();
    CHECK(guard.GetState() == GuardState::Alert && npc.GetPosition().z == 6);
    target.SetPosition(Vector3(0, 0, 9));
    step();
    step();
    CHECK(guard.GetState() == GuardState::Return && npc.GetPosition().z == 4.5f);
    guard.OnUpdate(npc, 3);
    step();
    step();
    CHECK(guard.GetState() == GuardState::Idle && npc.GetPosition().z == 0);

    target.SetPosition(Vector3(0, 0, 8));
    step();
    guard.OnUpdate(npc, desc.alertDuration);
    step();
    CHECK(guard.GetState() == GuardState::Chase);
    target.SetPosition(Vector3(0, 0, 12));
    step();
    CHECK(npc.GetPosition().z == 3);
    step();
    CHECK(guard.GetState() == GuardState::Return);
}

void TimedFlee()
{
    toy::Application app;
    Body npc(app), target(app);
    npc.SetupSensor(90, 10, character::EnemyVisionFilter(character::EnemyTargeting::Fixed), false, 2);
    target.SetPosition(Vector3(0, 0, 5));
    target.AddCollider(0, toy::C_BODY | toy::C_PLAYER_TEAM, 5);
    FleeBehaviorDesc desc;
    desc.fleeDurationMin = desc.fleeDurationMax = 0.25f;
    desc.observeDurationMin = desc.observeDurationMax = 0.5f;
    desc.resumeFleeDistance = 5;
    desc.stopRange = 1;
    FleeBehavior flee(desc);
    flee.SetTarget(&target);
    flee.OnStart(npc);
    using State = FleeBehavior::State;
    auto step = [&] { npc.Scan(); flee.OnUpdate(npc, 0.25f); return flee.GetState(); };
    CHECK(step() == State::Idle);
    CHECK(step() == State::Flee && npc.GetPosition().z == -1);
    CHECK(step() == State::Observe);
    CHECK(step() == State::Observe);
    target.SetPosition(Vector3(0, 0, 4));
    CHECK(step() == State::Observe);
    CHECK(step() == State::Flee && npc.GetPosition().z == -2);
    target.SetPosition(Vector3(0, 0, -1));
    CHECK(step() == State::Observe);
    CHECK(step() == State::Observe);
    CHECK(step() == State::Observe);
    target.SetPosition(Vector3(0, 0, 30));
    CHECK(step() == State::Observe);
    CHECK(step() == State::Idle);
}

void FixedTargetFlee()
{
    toy::Application app;
    Body npc(app), leader(app), ally(app);
    npc.SetupSensor(90, 10, character::EnemyVisionFilter(character::EnemyTargeting::Fixed), false, 2);
    leader.SetPosition(Vector3(0, 0, 5));
    auto* player = leader.AddCollider(0, toy::C_BODY | toy::C_PLAYER_TEAM, 5);
    player->SetEnabled(false);
    ally.AddCollider(1, toy::C_BODY | toy::C_PLAYER_TEAM);
    FleeBehavior flee({});
    flee.SetTarget(&leader);
    flee.OnStart(npc);
    // KitStateMachine は遷移予約を次フレームの先頭で適用する。
    auto step = [&] {
        npc.Scan();
        flee.OnUpdate(npc, 0.016f);
    };
    step();
    step();
    CHECK(npc.CanSee(ally) && flee.GetState() == FleeBehavior::State::Idle);
    player->SetEnabled(true);
    step();
    step();
    CHECK(flee.GetState() == FleeBehavior::State::Flee);
    // 時間指定なしの逃走は途中で観察に入らない。
    flee.OnUpdate(npc, 1.0f);
    step();
    CHECK(flee.GetState() == FleeBehavior::State::Flee);
    flee.SetTarget(nullptr);
    step();
    step();
    CHECK(flee.GetState() == FleeBehavior::State::Idle);
}
} // namespace

void RunBehaviorTests()
{
    AgentContracts();
    StateMachineContracts();
    AgentStateLifecycle();
    AgentStateRules();
    ScriptedMovement();
    PlayerInputContracts();
    PatrolDestinations();
    RoundTiming();
    MagicResources();
    ProjectileFlight();
    ConfirmedMenu();
    CombatRoutines();
    ChaseStopsAtRange();
    WanderAroundPlacement();
    FollowDistances();
    GuardTerritory();
    TimedFlee();
    FixedTargetFlee();
}
} // namespace tests
