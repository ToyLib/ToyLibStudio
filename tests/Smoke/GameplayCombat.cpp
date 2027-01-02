#include "GameplaySmoke.h"
#include "GameplayPreview.h"
#include "ActionLifecycle.h"
#include "KitCharacter/Behavior/StateGraphJson.h"
#include "KitCharacter/Asset/CharacterAsset.h"
#include "Engine/Core/Application.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "KitUI/HUD/HudJson.h"
#include "../../Game/ProjectData.h"
#include "KitCharacter/Module/CharacterModule.h"
#include "KitGameplay/TargetSelector.h"
#include "ToyKit.h"
#include "KitCharacter/Actions/Combat/AttackAction.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/Behavior/CombatSettings.h"
#include <limits>
#include "Physics/PhysWorld.h"
#include "ToyLib.h"
#include "../../ToyKitGear/Apps/CharacterDesigner/RuntimePreview.h"
#include "../../Game/OniTaiji/src/Field/FieldScene.h"
#include "Physics/BoundingVolumeComponent.h"

namespace
{
using namespace toy::kit;
using gameplay::DrawPreview;

void CheckCombatHeal(toy::Application& app)
{
    namespace rt = toy::kit::runtime;
    using namespace toy::kit::character;
    auto data = ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json");
    toy::Actor floor(&app);
    auto* ground = floor.CreateComponent<toy::ColliderComponent>();
    ground->SetFlags(toy::C_GROUND);
    ground->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-8, -1, -8), Vector3(8, 0, 8));
    floor.ComputeWorldTransform();
    CombatHealDesc heal{"Test.Ally", "cast"};
    heal.resource = "MP";
    heal.cost = 8;
    data.actions.emplace_back(heal);
    heal.target = CombatHealDesc::Target::Area;
    heal.id = "Test.AreaHeal";
    data.actions.emplace_back(heal);
    CHECK(ParseCharacter(CharacterJson(data)).actions == data.actions);
    const game_entry::ProjectData paths("Game/OniTaiji");
    const auto prepared = ResolveCharacterTemplate(rt::CharacterResolver::ForProject(paths, data), data);
    rt::CharacterRuntime caster(&app, prepared.Instantiate(), {}, nullptr);
    rt::CharacterRuntime ally(&app, prepared.Instantiate(), {}, nullptr);
    auto& body = caster.GetBody();
    auto& friendBody = ally.GetBody();
    rt::CharacterRegistry registry;
    registry.Standard(data);
    rt::ActionController controller;
    controller.actions = registry.actions;
    rt::BehaviorContext ctx{body, friendBody.GetTargetHandle(), controller};
    ctx.allowed = {"Test.Ally", "Test.AreaHeal"};
    ctx.owner = "Battle";
    auto pool = caster.Resource("MP").lock();
    CHECK(pool && !ctx.Request("Test.Ally").handle);
    friendBody.SetInt("hp", 50);
    const auto cancelled = ctx.Request("Test.Ally");
    CHECK(cancelled.handle && ctx.Cancel(cancelled.handle) && pool->pool.Value() == 100);
    auto run = [&](const char* id)
    {
        const auto receipt = ctx.Request(id);
        CHECK(receipt.handle);
        for (int i = 0; i < 180 && !controller.Active().empty(); ++i)
        {
            app.GetActorManager()->Update(1.f / 60.f, false);
            controller.Update(body, 1.f / 60.f);
        }
        CHECK(ctx.Status(receipt.handle).status == rt::ActionStatus::Completed);
    };
    run("Test.Ally");
    CHECK(friendBody.GetStatus()->hp == 60 && pool->pool.Value() == 92);
    body.SetInt("hp", 40);
    run("Test.AreaHeal");
    CHECK(body.GetStatus()->hp == 50 && friendBody.GetStatus()->hp == 70 && pool->pool.Value() == 84);
    auto companion = ReadCharacter("Game/OniTaiji/KitGear/Characters/SarukichiCompanion.json");
    companion.resources["MP"] = {20.f, 0.f};
    heal.target = CombatHealDesc::Target::Ally;
    heal.id = "Test.Support";
    heal.motion = "attack";
    companion.actions.emplace_back(heal);
    CHECK(ParseCharacter(CharacterJson(companion)).actions == companion.actions);
    auto support = ResolveCharacterTemplate(rt::CharacterResolver::ForProject(paths, companion), companion);
    rt::CharacterRuntime helper(&app, support.Instantiate(), {}, &body);
    auto& medic = helper.GetBody();
    medic.SetPosition(body.GetPosition() + Vector3(1, 0, 0));
    rt::CharacterRegistry helperActions;
    helperActions.Standard(companion);
    rt::ActionController supportController;
    supportController.actions = helperActions.actions;
    rt::BehaviorContext request{medic, {}, supportController};
    request.leader = body.GetTargetHandle();
    request.allowed = {heal.id};
    request.owner = "Support";
    CHECK(request.Request(heal.id).handle);
    for (int i = 0; i < 120 && !supportController.Active().empty(); ++i)
    {
        app.GetActorManager()->Update(.05f, false);
        supportController.Update(medic, .05f);
    }
    const auto mp = medic.Resource("MP").lock();
    CHECK(mp);
    CHECK(mp->pool.Value() == 12);
    CHECK(body.GetStatus()->hp == 60);
}

void CheckAreaAttack(toy::Application& app)
{
    namespace rt = toy::kit::runtime;
    using namespace toy::kit::character;
    auto data = ReadCharacter("Game/OniTaiji/KitGear/Characters/Orc.json");
    data.actions.emplace_back(AreaAttackDesc{"Test.Area", "attack", 2.f, 1.f, .2f, 7, true});
    CHECK(ParseCharacter(CharacterJson(data)).actions == data.actions);
    rt::CharacterRegistry registry;
    registry.Standard(data);
    Character body(&app, MakeEnemyCreateInfo(data, EnemyTargeting::Fixed));
    toy::Actor floor(&app);
    auto* ground = floor.CreateComponent<toy::ColliderComponent>();
    ground->SetFlags(toy::C_GROUND);
    ground->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-8, -1, -8), Vector3(8, 0, 12));
    floor.ComputeWorldTransform();
    const auto hero = ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json");
    Character first(&app, MakePlayerCreateInfo(hero));
    Character second(&app, MakePlayerCreateInfo(hero));
    first.SetPosition(Vector3(0, 0, 3));
    second.SetPosition(Vector3(1, 0, 3));
    int hits{};
    second.OnAttackReceived().Connect([&hits](const auto& event)
    {
        CHECK(event.parameters.GetInt("damage") == 7);
        ++hits;
    });
    rt::ActionController controller;
    controller.actions = registry.actions;
    rt::BehaviorContext ctx{body, first.GetTargetHandle(), controller};
    ctx.allowed = {"Test.Area"};
    ctx.owner = "Battle";
    const auto action = ctx.Request("Test.Area");
    CHECK(action.handle);
    const auto warning = rt::InspectArea(*controller.Active().at(action.handle).instance);
    CHECK(warning && warning->center.z == 3 && warning->radius == 2);
    first.SetPosition(Vector3(0, 0, 10));
    for (int i = 0; i < 120 && !controller.Active().empty(); ++i)
    {
        app.GetActorManager()->Update(.05f, false);
        controller.Update(body, .05f);
    }
    CHECK(hits == 1 && ctx.Status(action.handle).status == rt::ActionStatus::Completed);
}

void CheckKiting(toy::Application& app)
{
    namespace rt = toy::kit::runtime;
    using namespace toy::kit::character;
    const auto data = ReadCharacter("Game/OniTaiji/KitGear/Characters/Hisui.json");
    const auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), data);
    const auto& registry = resolver.registry;
    Character body(&app, MakeCharacterCreateInfo(data));
    Character target(&app, MakePlayerCreateInfo(ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json")));
    for (const auto* language : {"Lua", "C++"})
    {
        StateDefinition row{"Trial", "ToyKit.Preset.RangedAndMelee", {}, {{"closeResponse", 3},
            {"keepRange", 1}, {"dodgeChance", 1}, {"repositionChance", 1}, {"repositionSec", .25f}}, language};
        row.actionBindings = {{"attack", ""}, {"dodge", "ToyKit.Dodge"}};
        const auto slots = registry.behaviors.at(row.behavior).ResolveActions(row.actionBindings);
        auto behavior = ResolveBehavior(resolver, row, data.id);
        CHECK(behavior->PrepareEnter().empty());
        action_tests::Counters counts;
        rt::ActionController controller;
        rt::BehaviorContext ctx{body, target.GetTargetHandle(), controller, "Trial"};
        ctx.parameters = registry.ResolveParameters(row);
        ctx.traits = {{"airborneAttack", 0}, {"meleeReach", 3}};
        ctx.actionSlots = slots.slots;
        ctx.allowed = slots.ids;
        for (const auto& action : slots.ids)
        {
            auto spec = action_tests::Spell(counts, action);
            spec.argument = registry.actions.at(action).argument;
            if (action != "ToyKit.Dodge" && action != "ToyKit.ProjectileAttack")
            {
                spec.create = {};
                spec.handler = [](auto&, const auto&) { return true; };
            }
            controller.actions.emplace(action, std::move(spec));
        }
        std::string last;
        ctx.onResult = [&](const auto& action, auto result, auto)
        {
            CHECK(result == rt::ActionResult::Started);
            last = action;
        };
        behavior->Lifecycle(ctx, rt::Phase::Enter);
        const auto step = [&](float distance, const char* expected)
        {
            target.SetPosition(body.GetPosition() + Vector3(0, 0, distance));
            last.clear();
            behavior->Tick(ctx, .125f);
            CHECK(behavior->Diagnostic().empty() && last == expected);
            controller.Update(body, .5f);
        };
        step(2, "ToyKit.Dodge");
        step(2, "ToyKit.Retreat");
        step(2, "ToyKit.Strafe");
        step(8, "ToyKit.ProjectileAttack");
        step(8, "ToyKit.EndAim");
        step(8, "ToyKit.Strafe");
        step(8, "ToyKit.Strafe");
        step(2, "ToyKit.Dodge");
        ctx.parameters["closeResponse"] = 4;
        step(2, "ToyKit.Retreat");
        ctx.traits["airborneAttack"] = 1;
        ctx.traits["flight"] = 2;
        ctx.parameters["keepRange"] = 0;
        step(2, "ToyKit.EndAim");
    }
}

void CheckReactions(toy::Application& app)
{
    namespace rt = toy::kit::runtime;
    using namespace toy::kit::character;
    const auto data = ReadCharacter("Game/OniTaiji/KitGear/Characters/Orc.json");
    const auto hero = ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json");
    const auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), data);
    const auto& registry = resolver.registry;
    toy::Actor floor(&app);
    auto* ground = floor.CreateComponent<toy::ColliderComponent>();
    ground->SetFlags(toy::C_GROUND);
    ground->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-10, -1, -10), Vector3(10, 0, 10));
    floor.ComputeWorldTransform();
    for (const auto* language : {"Lua", "C++"})
    {
        for (bool guard : {true, false})
        {
            Character body(&app, MakeEnemyCreateInfo(data, EnemyTargeting::Fixed));
            Character target(&app, MakePlayerCreateInfo(hero));
            target.SetPosition(Vector3(0, 0, 2));
            for (int i = 0; i < 10; ++i)
            {
                app.GetActorManager()->Update(.02f, false);
                app.GetPhysWorld()->Step();
            }
            const auto id = guard ? "ToyKit.Preset.GuardAndCounter" : "ToyKit.Preset.DodgeAndCounter";
            StateDefinition row{"Trial", id, {}, {{"reactionChance", 1}, {"counterChance", 1},
                {"reactionDelaySec", .125f}, {"counterDelaySec", 0}, {"attackRange", 5}}, language};
            if (!guard)
            {
                row.parameters["dodgeDirection"] = 2;
            }
            auto behavior = ResolveBehavior(resolver, row, data.id);
            CHECK(behavior->PrepareEnter().empty());
            rt::ActionController controller;
            controller.actions = registry.actions;
            action_tests::Counters counts;
            controller.actions.at("ToyKit.Melee") = action_tests::Spell(counts, "ToyKit.Melee");
            const auto slots = registry.behaviors.at(id).ResolveActions();
            rt::BehaviorContext ctx{body, target.GetTargetHandle(), controller, "Trial"};
            ctx.actionSlots = slots.slots;
            ctx.allowed = slots.ids;
            ctx.parameters = registry.ResolveParameters(row);
            int attempts{};
            ctx.onResult = [&](const auto& action, auto result, auto)
            {
                if (action == "ToyKit.Guard" || action == "ToyKit.Dodge")
                {
                    CHECK(result == rt::ActionResult::Started);
                    ++attempts;
                }
            };
            behavior->Lifecycle(ctx, rt::Phase::Enter);
            const auto tick = [&]()
            {
                behavior->Tick(ctx, .0625f);
                CHECK(behavior->Diagnostic().empty());
            };
            const auto attack = [&]()
            {
                const auto clips = hero.ResolveMotions();
                CHECK(target.PlayAttack(clips.attack, clips.idle, {.3f, .6f}));
                CHECK(ctx.TargetAttacking());
            };
            target.SetRotation(Quaternion(Vector3::UnitY, 3.14159265f));
            CHECK(ctx.TargetFacingMe());
            ctx.parameters["reactionChance"] = 0;
            attack();
            const auto first = ctx.TargetAttackId();
            tick();
            ctx.parameters["reactionChance"] = 1;
            tick();
            tick();
            CHECK(!attempts);
            target.CancelAttack();
            attack();
            // 向き・間合い・対象喪失の条件が改善しても同じ攻撃を再抽選しない。
            target.SetRotation(Quaternion::Identity);
            CHECK(!ctx.TargetFacingMe());
            tick();
            target.SetRotation(Quaternion(Vector3::UnitY, 3.14159265f));
            tick();
            tick();
            CHECK(!attempts);
            target.CancelAttack();
            attack();
            ctx.parameters["reactionRange"] = 1;
            tick();
            ctx.parameters["reactionRange"] = 4.5f;
            tick();
            tick();
            CHECK(!attempts);
            target.CancelAttack();
            attack();
            tick();
            ctx.target = {};
            tick();
            ctx.target = target.GetTargetHandle();
            tick();
            tick();
            CHECK(!attempts);
            target.CancelAttack();
            attack();
            CHECK(ctx.TargetAttackId() != first);
            tick();
            CHECK(!attempts);
            tick();
            CHECK(attempts == 1);
            if (guard)
            {
                controller.Update(body, .2f);
                target.DealAreaHit(body, target.GetPosition(), 1);
            }
            controller.Update(body, 1.f);
            tick();
            CHECK(counts.starts == 1);
            controller.Update(body, 1.f);
            tick();
            tick();
            CHECK(attempts == 1);
            controller.Stop(body, "Exit");
        }
    }
}

void CheckGuard(toy::Application& app)
{
    namespace rt = toy::kit::runtime;
    using namespace toy::kit::character;
    auto data = ReadCharacter("Game/OniTaiji/KitGear/Characters/Orc.json");
    auto& shield = data.AddAction<GuardDesc>();
    shield.id = "Test.Shield";
    shield.startup = .1f;
    rt::CharacterRegistry registry;
    registry.Standard(data);
    toy::Actor floor(&app);
    auto* ground = floor.CreateComponent<toy::ColliderComponent>();
    ground->SetFlags(toy::C_GROUND);
    ground->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-8, -1, -8), Vector3(8, 0, 8));
    floor.ComputeWorldTransform();
    Character body(&app, MakeEnemyCreateInfo(data, EnemyTargeting::Fixed));
    Character target(&app, MakePlayerCreateInfo(ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json")));
    target.SetPosition(Vector3(0, 0, 5));
    {
        auto items = std::make_shared<InteractionList>();
        int count{};
        items->Add(body, {6.f, "Talk", {}, [&count] { ++count; }});
        registry.BindInteractions(items);
        const auto interact = registry.services.at("ToyKit.Interact");
        CHECK(interact(target, {}) && count == 1);
        items.reset();
        CHECK(!interact(target, {}) && count == 1);
    }
    rt::ActionController controller;
    controller.actions = registry.actions;
    rt::BehaviorContext ctx{body, target.GetTargetHandle(), controller};
    CHECK(ctx.TargetId() == target.GetTargetHandle().InstanceId());
    CHECK(!ctx.TargetAttacking() && !ctx.TargetAttackActive());
    ctx.target = {};
    CHECK(!ctx.TargetId() && !ctx.TargetFacingMe() && !ctx.TargetAttackId());
    ctx.target = target.GetTargetHandle();
    ctx.owner = "Battle";
    ctx.allowed = {"ToyKit.Guard", "Test.Shield", "ToyKit.Dodge", "ToyKit.MoveTo", "ToyKit.Melee"};
    auto tick = [&](float dt)
    {
        controller.Update(body, dt);
        app.GetActorManager()->Update(dt, false);
        app.GetPhysWorld()->Step();
    };
    CHECK(!ctx.Request("ToyKit.Guard").handle);
    for (int i = 0; i < 10; ++i)
    {
        tick(.02f);
    }
    CHECK(body.IsGrounded());
    CHECK(!target.IsGuarding());
    for (float duration : {0.f, .1f, NAN})
    {
        CHECK(!ctx.Request("Test.Shield", nullptr, {}, {}, {}, {}, {}, rt::GuardRequest{duration}).handle);
    }
    for (int hz : {20, 60})
    {
        const float dt = 1.f / hz;
        auto script = rt::MakeLuaStateBehavior({}, "Guard", std::make_shared<const std::string>(R"lua(
            return {onEnter=function(self,ctx)
                local result, h = ctx:request("Test.Shield", {duration=0.5})
                assert(result == "Started" and h)
            end}
        )lua"));
        CHECK(script->PrepareEnter().empty());
        script->Lifecycle(ctx, rt::Phase::Enter);
        CHECK(script->Diagnostic().empty() && controller.Active().size() == 1);
        const auto handle = controller.Active().begin()->first;
        CHECK(body.IsGuarding() && !target.IsGuarding());
        CHECK(!ctx.Request("ToyKit.Guard").handle);
        CHECK(!ctx.Request("ToyKit.Melee").handle);
        CHECK(!ctx.Request("ToyKit.Dodge", nullptr, {}, {}, {}, {}, rt::DodgeRequest{1, 0}).handle);
        for (int i = 0; i < hz / 2; ++i)
        {
            CHECK(body.InspectGuard() && body.InspectGuard()->ready == (i >= hz / 10));
            tick(dt);
        }
        CHECK(!ctx.GuardSucceeded(handle));
        CHECK(!body.IsGuarding() && ctx.Status(handle).reason == "expired");
    }
    // 防御結果は終了したハンドルと実際の攻撃元の組み合わせで参照する。
    const auto shieldRun = ctx.Request("Test.Shield", nullptr, {}, {}, {}, {}, {}, rt::GuardRequest{.4f});
    CHECK(shieldRun.handle);
    tick(.15f);
    target.DealAreaHit(body, target.GetPosition(), 1);
    CHECK(body.InspectGuard() && body.InspectGuard()->blockedTarget);
    tick(.3f);
    CHECK(ctx.GuardSucceeded(shieldRun.handle));
    ctx.target = {};
    CHECK(!ctx.GuardSucceeded(shieldRun.handle));
    ctx.target = target.GetTargetHandle();
    for (const std::string args : {"{speed=1}", "{duration='1'}", "1"})
    {
        auto invalid = rt::MakeLuaStateBehavior({}, "InvalidGuard", std::make_shared<const std::string>(
            "return {onEnter=function(self,ctx) ctx:request('Test.Shield'," + args + ") end}"));
        CHECK(invalid->PrepareEnter().empty());
        invalid->Lifecycle(ctx, rt::Phase::Enter);
        CHECK(!invalid->Diagnostic().empty() && !body.IsGuarding());
    }
    const auto moving = ctx.Request("ToyKit.MoveTo", nullptr, {}, {}, {}, rt::MoveToRequest{2, 0});
    CHECK(moving.handle);
    const auto held = ctx.Request("ToyKit.Guard");
    CHECK(ctx.Status(moving.handle).reason == "Preempted");
    CHECK(held.handle && ctx.Cancel(held.handle) && !body.IsGuarding());
    CHECK(ctx.Request("ToyKit.Dodge", nullptr, {}, {}, {}, {}, rt::DodgeRequest{1, 0}).handle);
    controller.Damaged(body, true);
}

void CheckDodge(toy::Application& app)
{
    namespace rt = toy::kit::runtime;
    using namespace toy::kit::character;
    auto data = ReadCharacter("Game/OniTaiji/KitGear/Characters/Orc.json");
    auto& back = data.AddAction<DodgeDesc>();
    back.id = "Test.Back";
    back.distance = 1.5f;
    back.cooldown = .5f;
    // 同じクリップで MoveTo を中断しても、古い処理の Finish が待機に戻さない。
    data.motions.wander = data.motions.retreat;
    back.invulnerable = DodgeWindow{.0625f, .1875f};
    rt::CharacterRegistry registry;
    registry.Standard(data);
    toy::Actor floor(&app);
    auto* ground = floor.CreateComponent<toy::ColliderComponent>();
    ground->SetFlags(toy::C_GROUND);
    ground->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-8, -1, -8), Vector3(8, 0, 8));
    floor.ComputeWorldTransform();
    Character body(&app, MakeEnemyCreateInfo(data, EnemyTargeting::Fixed));
    Character target(&app, MakePlayerCreateInfo(ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json")));
    target.SetPosition(Vector3(0, 0, 5));
    rt::ActionController controller;
    controller.actions = registry.actions;
    rt::BehaviorContext ctx{body, target.GetTargetHandle(), controller};
    ctx.owner = "Battle";
    ctx.allowed = {"ToyKit.Dodge", "Test.Back", "ToyKit.MoveTo", "ToyKit.Melee"};
    auto dodge = [&](float x, float z, const char* id = "ToyKit.Dodge")
    {
        return ctx.Request(id, nullptr, {}, {}, {}, {}, rt::DodgeRequest{x, z});
    };
    auto tick = [&](float dt)
    {
        controller.Update(body, dt);
        app.GetActorManager()->Update(dt, false);
        app.GetPhysWorld()->Step();
    };
    CHECK(dodge(1, 0).result == rt::ActionResult::Rejected);
    for (int i = 0; i < 10; ++i)
    {
        tick(.02f);
    }
    CHECK(body.IsGrounded());
    CHECK(ctx.Request("ToyKit.Dodge").result == rt::ActionResult::Rejected);
    CHECK(dodge(0, 0).result == rt::ActionResult::Rejected);
    CHECK(dodge(NAN, 1).result == rt::ActionResult::Rejected);
    for (int hz : {20, 60})
    {
        const float dt = 1.f / hz;
        for (const auto direction : {Vector3::UnitX, Vector3(-1, 0, 0), Vector3::UnitZ, Vector3(0, 0, -1), Vector3(1, 0, 1)})
        {
            body.SetPosition(Vector3::Zero);
            tick(dt);
            const auto before = body.GetForward();
            const auto run = dodge(direction.x, direction.z);
            CHECK(run.handle && !dodge(0, -1, "Test.Back").handle);
            CHECK(!ctx.Request("ToyKit.Melee").handle);
            for (int i = 0; i < hz / 4; ++i)
            {
                tick(dt);
            }
            CHECK(std::abs(body.GetPosition().Length() - 2.f) < .002f);
            CHECK(Vector3::Dot(body.GetForward(), before) > .999f);
            CHECK(ctx.Status(run.handle).status == rt::ActionStatus::Running);
            for (int i = 0; i < hz / 10; ++i)
            {
                tick(dt);
            }
            CHECK(ctx.Status(run.handle).reason == "dodged");
            CHECK(!dodge(0, -1, "Test.Back").handle);
            controller.Update(body, .61f);
        }
    }

    body.SetPosition(Vector3::Zero);
    tick(.02f);
    auto script = rt::MakeLuaStateBehavior({}, "Dodge", std::make_shared<const std::string>(R"lua(
        return {onEnter=function(self,ctx)
            local result, h = ctx:request("Test.Back", {x=0, z=-1})
            assert(result == "Started" and h)
        end}
    )lua"));
    CHECK(script->PrepareEnter().empty());
    script->Lifecycle(ctx, rt::Phase::Enter);
    CHECK(script->Diagnostic().empty() && controller.Active().size() == 1);
    CHECK(body.MotionPlayer()->CurrentClip() == data.ResolveMotions().retreat);
    int hits{};
    body.OnAttackReceived().Connect([&](const auto&) { ++hits; });
    const auto hit = [&] { body.ReceiveHit({{"damage", 1}}); };
    hit();
    CHECK(hits == 1);
    tick(.0625f);
    hit();
    CHECK(hits == 1);
    target.SetPosition(Vector3(5, 0, 0));
    tick(.125f);
    hit();
    CHECK(hits == 2);
    tick(.0625f);
    CHECK(std::abs(body.GetPosition().z + 1.5f) < .001f);
    hit();
    CHECK(hits == 3);
    tick(.11f);
    CHECK(controller.History().back().reason == "dodged");
    controller.Update(body, .5f);
    const auto moving = ctx.Request("ToyKit.MoveTo", nullptr, {}, {}, {}, rt::MoveToRequest{2, 0});
    CHECK(moving.handle);
    tick(.05f);
    const auto interrupt = dodge(0, -1, "Test.Back");
    CHECK(interrupt.handle && ctx.Status(moving.handle).reason == "Preempted");
    CHECK(body.MotionPlayer()->CurrentClip() == data.ResolveMotions().retreat);
    tick(.08f);
    CHECK(ctx.Cancel(interrupt.handle));
    hit();
    CHECK(hits == 4 && !dodge(1, 0).handle);
    // 同じ登録表で生成した別の個体は回避できる。
    rt::ActionController other;
    other.actions = registry.actions;
    rt::BehaviorContext second{target, {}, other};
    second.allowed = {"ToyKit.Dodge"};
    second.owner = "Other";
    const auto independent = second.Request("ToyKit.Dodge", nullptr, {}, {}, {}, {}, rt::DodgeRequest{1, 0});
    CHECK(independent.handle && second.Cancel(independent.handle));
    controller.Update(body, .5f);
    const auto damage = dodge(1, 0);
    hit();
    CHECK(hits == 5);
    controller.Damaged(body, false);
    CHECK(ctx.Status(damage.handle).reason == "Damage");
    controller.Update(body, .61f);
    const auto exit = dodge(1, 0);
    controller.Leave(body, ctx.owner, false, "Exit");
    CHECK(ctx.Status(exit.handle).reason == "Exit");
    controller.Update(body, .61f);

    const auto death = dodge(0, -1, "Test.Back");
    CHECK(death.handle);
    tick(.08f);
    controller.Damaged(body, true);
    CHECK(ctx.Status(death.handle).reason == "Death" && !body.IsDodging());
    hit();
    CHECK(hits == 6);
    controller.Update(body, .51f);

    body.SetPosition(Vector3::Zero);
    target.SetPosition(Vector3(0, 0, 5));
    toy::Actor wall(&app);
    auto* obstacle = wall.CreateComponent<toy::ColliderComponent>();
    obstacle->SetFlags(toy::C_WALL);
    const auto radius = body.GetBodyCollider()->GetBoundingVolume()->GetOBB()->radius;
    const float edge = std::max(radius.x, radius.z) + 1.05f;
    obstacle->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-5, 0, -edge - .2f), Vector3(5, 5, -edge));
    wall.ComputeWorldTransform();
    for (int i = 0; i < 5; ++i)
    {
        tick(.02f);
    }
    const auto blocked = dodge(0, -1);
    CHECK(blocked.handle);
    controller.Update(body, .5f);
    CHECK(ctx.Status(blocked.handle).reason == "blocked");
    CHECK(std::abs(body.GetPosition().z + 1.f) < .01f);
    controller.Update(body, .61f);
    CHECK(!dodge(0, -1).handle);
    const auto alternate = ctx.Request("ToyKit.Dodge", nullptr, {}, {}, {}, {}, rt::DodgeRequest{0, -1, 1});
    CHECK(alternate.handle);
    controller.Update(body, .5f);
    CHECK(ctx.Status(alternate.handle).reason == "dodged" && body.GetPosition().x > 1.f);
    controller.Update(body, .61f);
    body.SetPosition(Vector3(0, 0, -1));
    CHECK(dodge(0, 1).handle);
    controller.Update(body, .5f);
    CHECK(controller.History().back().reason == "dodged");
    controller.Update(body, .61f);
    body.SetPosition(Vector3(0, 0, 7));
    target.SetPosition(Vector3(0, 0, 12));
    tick(.02f);
    const auto cliff = dodge(0, 1);
    CHECK(cliff.handle);
    controller.Update(body, .5f);
    CHECK(ctx.Status(cliff.handle).reason == "blocked" && body.GetPosition().z < 9.f);
    for (const std::string args : {"{x=1}", "{x=1,z=0,fallbackSide=2}", "{x=1,z=0,speed=5}", "{x='1',z=0}"})
    {
        auto invalid = rt::MakeLuaStateBehavior({}, "InvalidDodge", std::make_shared<const std::string>(
            "return {onEnter=function(self,ctx) ctx:request('Test.Back'," + args + ") end}"));
        CHECK(invalid->PrepareEnter().empty());
        invalid->Lifecycle(ctx, rt::Phase::Enter);
        CHECK(!invalid->Diagnostic().empty());
    }
}

void CheckMoveTo(toy::Application& app)
{
    using namespace toy::kit::character;
    namespace rt = toy::kit::runtime;
    auto data = ReadCharacter("Game/OniTaiji/KitGear/Characters/Noriko.json");
    data.actions.emplace_back(PresetActionDesc{"Test.Go", "MoveTo"});
    rt::CharacterRegistry registry;
    registry.Standard(data);
    toy::Actor floor(&app);
    auto* ground = floor.CreateComponent<toy::ColliderComponent>();
    ground->SetFlags(toy::C_GROUND);
    ground->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-8, -1, -8), Vector3(8, 0, 8));
    floor.ComputeWorldTransform();
    Character npc(&app, MakeNPCCreateInfo(data));
    rt::ActionController controller;
    controller.actions = registry.actions;
    rt::BehaviorContext ctx{npc, {}, controller};
    ctx.allowed = {"Test.Go", "ToyKit.WalkToOffset", "ToyKit.Wait", "ToyKit.MoveToTarget", "ToyKit.Orbit"};
    const auto wait = ctx.Request("ToyKit.Wait");
    CHECK(wait.handle && !ctx.Request("ToyKit.Wait").handle);
    controller.Update(npc, .5f);
    CHECK(ctx.Status(wait.handle).status == rt::ActionStatus::Running);
    controller.Update(npc, .5f);
    CHECK(ctx.Status(wait.handle).status == rt::ActionStatus::Completed);
    ctx.owner = "Approach";
    ctx.home = Vector3(10, 0, 10);
    auto tick = [&](float dt)
    {
        controller.Update(npc, dt);
        app.GetActorManager()->Update(dt, false);
        app.GetPhysWorld()->Step();
    };
    auto start = [&](rt::MoveToRequest goal)
    {
        return ctx.Request("Test.Go", nullptr, {}, {}, {}, goal);
    };
    CHECK(ctx.Request("ToyKit.MoveTo").result == rt::ActionResult::Unavailable);
    for (int i = 0; i < 30 && !npc.IsGrounded(); ++i)
    {
        tick(.02f);
    }
    CHECK(npc.IsGrounded());
    CHECK(!ctx.Request("ToyKit.MoveToTarget").handle);
    {
        Character goal(&app, MakeNPCCreateInfo(data));
        goal.SetPosition(Vector3(3, 0, 0));
        ctx.target = goal.GetTargetHandle();
        auto script = rt::MakeLuaStateBehavior({}, "Timed", std::make_shared<const std::string>(R"lua(
            return {onEnter=function(self,ctx)
                local _, wait = ctx:request("ToyKit.Wait", {duration=0})
                local _, orbit = ctx:request("ToyKit.Orbit", {duration=.02, speed=1, side=-1, reverse=false})
                assert(wait and orbit)
            end, onExit=function(self,ctx)
                local _, move = ctx:request("ToyKit.MoveToTarget", {speed=3, stopDistance=1, timeout=2})
                assert(move and ctx:cancel(move))
            end}
        )lua"));
        CHECK(script->PrepareEnter().empty());
        script->Lifecycle(ctx, rt::Phase::Enter);
        CHECK(script->Diagnostic().empty() && controller.Active().size() == 2);
        controller.Update(npc, .05f);
        CHECK(controller.Active().empty());
        script->Lifecycle(ctx, rt::Phase::Exit);
        CHECK(script->Diagnostic().empty() && controller.Active().empty());
        const auto orbit = ctx.Request("ToyKit.Orbit");
        CHECK(orbit.handle);
        controller.Update(npc, .05f);
        CHECK(ctx.Cancel(orbit.handle));
        const auto follow = ctx.Request("ToyKit.MoveToTarget");
        CHECK(follow.handle);
        goal.SetPosition(npc.GetPosition());
        controller.Update(npc, .05f);
        CHECK(ctx.Status(follow.handle).status == rt::ActionStatus::Completed);
    }
    ctx.target = {};
    CHECK(ctx.Request("Test.Go").result == rt::ActionResult::Rejected);
    CHECK(start({}).result == rt::ActionResult::Rejected);
    CHECK(start({0, 0, 0}).result == rt::ActionResult::Rejected);
    CHECK(start({0, 0, 1, .01f}).result == rt::ActionResult::Rejected);
    CHECK(start({0, 0, 1, .1f, -1}).result == rt::ActionResult::Rejected);
    for (int hz : {20, 60})
    {
        const float dt = 1.f / hz;
        npc.SetPosition(Vector3::Zero);
        tick(dt);
        auto script = rt::MakeLuaStateBehavior({}, "Approach", std::make_shared<const std::string>(R"lua(
            return {onEnter=function(self,ctx)
                local result, h = ctx:request("Test.Go", {x=2, z=0})
                assert(result == "Started" and h)
                self.h = h
            end, onExit=function(self,ctx)
                local status, elapsed, reason = ctx:status(self.h)
                assert(status == "Completed" and reason == "arrived" and elapsed < 1)
            end}
        )lua"));
        CHECK(script->PrepareEnter().empty());
        script->Lifecycle(ctx, rt::Phase::Enter);
        CHECK(script->Diagnostic().empty() && controller.Active().size() == 1);
        CHECK(start({1, 0}).result == rt::ActionResult::Rejected);
        CHECK(ctx.Request("ToyKit.WalkToOffset").result == rt::ActionResult::Rejected);
        for (int i = 0; i < 2 * hz && !controller.Active().empty(); ++i)
        {
            tick(dt);
        }
        CHECK(std::abs(npc.GetPosition().x - 1.8f) < .001f);
        script->Lifecycle(ctx, rt::Phase::Exit);
        CHECK(script->Diagnostic().empty());
    }
    for (const std::string args : {"{x=1}", "{x=1,z=0,y=3}", "{x='1',z=0}"})
    {
        auto invalid = rt::MakeLuaStateBehavior({}, "Invalid", std::make_shared<const std::string>(
            "return {onEnter=function(self,ctx) ctx:request('Test.Go'," + args + ") end}"));
        CHECK(invalid->PrepareEnter().empty());
        invalid->Lifecycle(ctx, rt::Phase::Enter);
        CHECK(!invalid->Diagnostic().empty() && controller.Active().empty());
    }
    const auto arrived = start({1.8f, 0});
    tick(.1f);
    CHECK(ctx.Status(arrived.handle).reason == "arrived");
    const auto timeout = start({4, 0, 2, .2f, .1f});
    controller.Update(npc, 1.f);
    CHECK(ctx.Status(timeout.handle).reason == "timeout");
    CHECK(std::abs(npc.GetPosition().x - 2.f) < .001f);
    const auto slow = start({3, 0, .01f});
    for (int i = 0; i < 20; ++i)
    {
        tick(.05f);
    }
    CHECK(ctx.Cancel(slow.handle));
    const auto hit = start({4, 0});
    controller.Damaged(npc, false);
    CHECK(ctx.Status(hit.handle).reason == "Damage");
    const auto exit = start({4, 0});
    controller.Leave(npc, ctx.owner, false, "Exit");
    CHECK(ctx.Status(exit.handle).reason == "Exit");
    const auto death = start({4, 0});
    controller.Damaged(npc, true);
    CHECK(ctx.Status(death.handle).reason == "Death");
    auto blocked = [&](rt::MoveToRequest goal)
    {
        const auto run = start(goal);
        for (int i = 0; i < 180 && !controller.Active().empty(); ++i)
        {
            tick(.05f);
        }
        CHECK(ctx.Status(run.handle).status == rt::ActionStatus::Failed);
        CHECK(ctx.Status(run.handle).reason == "blocked");
    };
    toy::Actor wall(&app);
    auto* obstacle = wall.CreateComponent<toy::ColliderComponent>();
    obstacle->SetFlags(toy::C_WALL);
    obstacle->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-6, 0, 2), Vector3(6, 5, 3));
    wall.ComputeWorldTransform();
    blocked({2, 6});
    CHECK(npc.GetPosition().z < 2);
    const auto retry = start({2, 5});
    for (int i = 0; i < 6; ++i)
    {
        tick(.05f);
    }
    wall.SetPosition(Vector3(15, 0, 0));
    wall.ComputeWorldTransform();
    for (int i = 0; i < 60 && !controller.Active().empty(); ++i)
    {
        tick(.05f);
    }
    CHECK(ctx.Status(retry.handle).reason == "arrived");
    blocked({2, -12});
    CHECK(npc.GetPosition().z > -8);
}

void CheckBossMelee(toy::Application& app, const std::string& id, int clip, int hz,
                    float distance = 4.f, float ratio = 0.f, bool blocked = false)
{
    namespace rt = toy::kit::runtime;
    using namespace toy::kit::character;
    const bool leap = id == "OniTaiji.LeapSmash";
    const bool overhead = id == "OniTaiji.Overhead";
    auto data = ReadCharacter(overhead ? "Game/OniTaiji/KitGear/Characters/Sarukichi.json" :
                                        "Game/OniTaiji/KitGear/Characters/Rasetsumaru.json");
    if (overhead)
    {
        const auto row = std::ranges::find(data.actions, id, ActionId);
        CHECK(row != data.actions.end());
        auto& melee = std::get<WindowMeleeDesc>(*row);
        CHECK(melee.approach && melee.approach->returnRatio == 0.f && melee.approach->stopDistance == 1.25f);
        melee.approach->returnRatio = ratio;
    }
    Character body(&app, MakeEnemyCreateInfo(data, EnemyTargeting::Fixed));
    Character target(&app, MakePlayerCreateInfo(ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json")));
    body.Gravity()->SetTickEnabled(false);
    target.Gravity()->SetTickEnabled(false);
    // 間合い計算が参照する被弾側の OBB を試験距離で更新しておく。
    target.SetPosition(Vector3(0, 0, distance));
    app.GetPhysWorld()->Step();
    app.GetActorManager()->Update(1.f / hz, false);
    toy::Actor wall(&app);
    if (blocked)
    {
        const float edge = body.GetBodyCollider()->GetBoundingVolume()->GetWorldAABB().max.z + .5f;
        auto* obstacle = wall.CreateComponent<toy::ColliderComponent>();
        obstacle->SetFlags(toy::C_WALL);
        obstacle->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-5, 0, edge), Vector3(5, 5, edge + .2f));
        wall.ComputeWorldTransform();
        app.GetPhysWorld()->Step();
    }
    rt::CharacterRegistry registry;
    registry.RegisterProject("OniTaiji", data);
    for (const auto& bind : registry.binders)
    {
        bind(registry, &app, body, data);
    }
    const auto& spec = registry.actions.at(id);
    StateTuning tuning;
    tuning.combat.attackRange = 4.f;
    const rt::ActionRequest request{.target = &target, .tuning = &tuning};
    const auto origin = body.GetPosition();
    target.SetPosition(origin + Vector3(0, 0, leap ? 7.01f : 4.01f));
    CHECK(!spec.canStart(body, request));
    target.SetPosition(origin + Vector3(0, 0, distance));
    CHECK(spec.canStart(body, request));
    auto action = spec.create();
    CHECK(action->TryStart(body, request));
    CHECK(body.MotionPlayer()->CurrentClip() == clip);
    if (leap)
    {
        CHECK(target.GetInt("OniTaiji.LeapTarget") == 1);
        target.SetPosition(origin + Vector3(8, 0, 0));
    }
    const float dt = 1.f / hz;
    float peak{};
    int intervals{};
    bool active{};
    for (int i = 0; i < 6 * hz && body.IsAttacking(); ++i)
    {
        app.GetPhysWorld()->Step();
        app.GetActorManager()->Update(dt, false);
        peak = std::max(peak, (body.GetPosition() - origin).Length());
        const bool enabled = body.IsAttackColliderActive();
        if (enabled && !active)
        {
            ++intervals;
        }
        active = enabled;
    }
    CHECK(action->Update(body, dt) == rt::ActionStatus::Completed);
    if (leap)
    {
        CHECK(target.GetInt("OniTaiji.LeapTarget") == 1);
        CHECK(std::abs(body.GetPosition().x - origin.x) < .001f);
    }
    action->Finish(body, {.status = rt::ActionStatus::Completed});
    if (leap)
    {
        CHECK(target.GetInt("OniTaiji.LeapTarget") == 0);
    }
    CHECK(!body.IsAttackColliderActive() && body.IsMovable());
    CHECK(intervals == (clip == 6 ? 3 : 1));
    if (blocked)
    {
        // 壁の手前で停止し、判定の余白を含めても壁を越えない。
        CHECK(peak > .47f && peak <= .501f);
        CHECK(std::abs(body.GetPosition().z - origin.z - peak) < .005f);
    }
    else
    {
        const float expected = leap ? std::clamp(distance - 4.f, 0.f, 3.f) :
                               overhead ? std::clamp(distance - 1.25f, 0.f, 1.f) : 0.f;
        CHECK(std::abs(peak - expected) < .001f);
        CHECK(std::abs(body.GetPosition().z - origin.z - expected * (1.f - ratio)) < .005f);
    }
}

void CheckWindowMelee(toy::Application& app)
{
    namespace rt = toy::kit::runtime;
    using namespace toy::kit::character;
    const auto hero = MakePlayerCreateInfo(ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json"));
    for (const std::string name : {"Sarukichi", "SarukichiCompanion", "Rasetsumaru"})
    {
        const auto data = ReadCharacter("Game/OniTaiji/KitGear/Characters/" + name + ".json");
        Character body(&app, MakeCharacterCreateInfo(data));
        rt::CharacterRegistry registry;
        registry.Standard(data);
        for (const auto& melee : data.ActionsOf<WindowMeleeDesc>())
        {
            const auto& spec = registry.actions.at(melee.id);
            for (int attempt = 0; attempt < 2; ++attempt)
            {
                auto action = spec.create();
                CHECK(!action->TryStart(body, {}));
                {
                    Character target(&app, hero);
                    target.SetPosition(body.GetPosition() + body.GetForward() * 2.f);
                    CHECK(action->TryStart(body, {.target = &target}));
                    CHECK(body.MotionPlayer()->CurrentClip() == ResolveMotionClips(data).at(melee.motion));
                }
                CHECK(action->Update(body, 1.f / 60.f) == rt::ActionStatus::Cancelled);
                action->Finish(body, {.status = rt::ActionStatus::Cancelled});
                CHECK(body.IsMovable() && !body.IsAttacking() && !body.IsAttackColliderActive());
            }
        }
    }
}

// 保存済みのキャラクター定義は変更せず、ゲームと同じマウントと生成経路を通す。
void CheckSwordSwing(toy::Application& app, int hz, bool behind)
{
    using namespace toy::kit::character;
    const auto data = ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json");
    const auto melee = std::get_if<SkillDesc>(&data.actions.at(0));
    CHECK(melee && melee->id == "ToyKit.Melee");
    Character hero(&app, MakePlayerCreateInfo(data));
    Character enemy(&app, MakeEnemyCreateInfo(ReadCharacter("Game/OniTaiji/KitGear/Characters/Orc.json"), EnemyTargeting::Fixed));
    hero.Gravity()->SetTickEnabled(false);
    enemy.Gravity()->SetTickEnabled(false);
    enemy.SetPosition(hero.GetForward() * (behind ? -2.5f : 2.5f));
    const auto* skin = hero.GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
    CHECK(skin && hero.Hitboxes().size() == 1);
    int hits{};
    enemy.OnAttackReceived().Connect([&](const AttackReceivedEvent&)
    {
        ++hits;
    });
    const auto clips = data.ResolveMotions();
    hero.PlayAnimation(clips.idle);
    const float dt = 1.f / hz;
    app.GetActorManager()->Update(dt, false);
    // 無効中の剣の座標が原点や前回の攻撃位置に残っていても間合いは変わらない。
    const auto reachAt = [&](const Vector3& origin)
    {
        hero.SetPosition(origin);
        enemy.SetPosition(origin + hero.GetForward() * (behind ? -2.5f : 2.5f));
        enemy.GetActorHandle().Resolve()->ComputeWorldTransform();
        return hero.MeleeReach(enemy.GetBodyCollider());
    };
    const auto checkReach = [&]
    {
        CHECK(!hero.IsAttackColliderActive());
        const float reach = reachAt(Vector3(50, 7, -30));
        CHECK(reach > 1.f && reach < 6.f);
        CHECK(std::abs(reach - reachAt(Vector3::Zero)) < .001f);
    };
    checkReach();
    CHECK(hero.PlayAttack(clips.attack, clips.idle, {melee->start, melee->end}));
    int samples{};
    for (int frame = 0; frame < hz * 2; ++frame)
    {
        app.GetActorManager()->Update(dt, false);
        app.GetPhysWorld()->Step();
        if (hero.IsAttackColliderActive())
        {
            Matrix4 sword;
            CHECK(skin->BoneWorld("sword", sword));
            const auto box = hero.Hitboxes().front()->GetBoundingVolume()->GetOBB();
            const auto center = Vector3::Transform(Vector3(0, .0095f, 0), sword);
            CHECK((box->pos - center).Length() < .001f);
            CHECK(std::abs(Vector3::Dot(box->axisY, Vector3::Normalize(sword.GetYAxis()))) > .999f);
            ++samples;
        }
    }
    CHECK(samples >= 2 && hits == (behind ? 0 : 1) && !hero.IsAttackColliderActive());
    checkReach();
}

void CheckPlayerCombat(toy::Application& app)
{
    struct Field : onitaiji::FieldScene
    {
        Field() : FieldScene("") {}
        void DefineWorld() override
        {
            SceneLayoutDesc layout;
            layout.player.emplace().type = "Momotaro";
            layout.player->position = Vector3(0, 30, 0);
            SetLayout(std::move(layout));
        }
        using FieldScene::ConnectSlot;
        using FieldScene::PlayerRuntime;
        using FieldScene::mPlayer;
        toy::ConfirmDialogActor* MakePauseDialog()
        {
            toy::ConfirmDialogActor::Desc desc;
            desc.font = StandardFont();
            desc.pauseGame = true;
            return CreateActor<toy::ConfirmDialogActor>(desc);
        }
    } field;
    const auto layout = ParseHudLayout(R"({"version":1,"id":"Combat","slots":[
        {"id":"PlayerHP","type":"Gauge","widget":{"source":{"type":"PlayerHP"}},"layout":{"size":[200,20]}},
        {"id":"PlayerMP","type":"Gauge","widget":{"source":{"type":"PlayerResource","resource":"MP"}},"layout":{"size":[200,20]}},
        {"id":"MagicCooldown","type":"Gauge","widget":{"source":{"type":"PlayerCooldown","resource":"MP"}},"layout":{"size":[200,20]}}
    ]})");
    const toy::UIRect root{Vector2::Zero, Vector2(1280,720)};
    auto gauge = [&](const char* id) { return field.Hud().Gauge(id); };
    auto cast = [&] {
        field.ProcessInput(toy::InputState::FromPressed({toy::Button::L2, toy::Button::South}));
        field.ProcessInput(toy::InputState::FromPressed({toy::Button::L2, toy::Button::South}));
        CHECK(field.PlayerRuntime()->Resource("MP").lock()->pool.Value() == 75);
        field.mPlayer->OnAttackActive().Emit({14});
        field.mPlayer->OnAttackActive().Emit({14});
    };
    field.Init({&app});
    CHECK(field.mPlayer && !field.PlayerRuntime()->Resource("MP").expired());
    auto previous = field.PlayerRuntime()->Resource("MP");
    auto& runtime = *field.PlayerRuntime();
    const auto& states = runtime.Machine();
    CHECK(states.Current() == "Field");
    runtime.Request({toy::kit::runtime::Operation::Change, "Battle", "test"});
    field.Tick(.01f);
    CHECK(states.Current() == "Battle");
    // 移動中に会話が始まり、次の更新前にゲームが停止しても待機姿勢に戻る。
    const auto motions = toy::kit::character::ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json").ResolveMotions();
    auto* skin = field.mPlayer->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
    CHECK(skin && skin->Animation());
    field.mPlayer->PlayAnimation(motions.run);
    CHECK(skin->Animation()->LoopClip() == motions.run);
    runtime.SetDialogue(true);
    CHECK(skin->Animation()->LoopClip() == motions.idle);
    CHECK(states.Current() == "Dialogue" && states.Elapsed() == 0);
    runtime.SetDialogue(false);
    CHECK(states.Current() == "Battle");
    CHECK(previous.lock() == field.PlayerRuntime()->Resource("MP").lock());
    field.Tick(.01f);
    field.Tick(.01f);
    CHECK(states.Current() == "Field");
    // HUD がない間にも詠唱でき、停止中は発動と自然回復を進めない。
    field.mPlayer->ReceiveHit({{"damage", 70}});
    cast();
    auto* pauseDialog = field.MakePauseDialog();
    pauseDialog->Show("Pause", [](bool) {});
    CHECK(app.GetUIStack()->IsGamePaused());
    field.Tick(1);
    CHECK(field.mPlayer->GetStatus()->hp == 30 && previous.lock()->pool.Value() == 75);
    CHECK(previous.lock()->cooldown.Progress() == 0);
    pauseDialog->Hide();
    field.Hud().SetLayout(layout, root);
    field.Tick(.5f);
    CHECK(states.Current() == "Field");
    CHECK(field.mPlayer->GetStatus()->hp == 60 && gauge("PlayerHP")->Ratio() == .6f);
    CHECK(gauge("PlayerMP")->Ratio() == .77f && gauge("MagicCooldown")->Ratio() == .125f);
    field.Tick(.5f);
    CHECK(states.Current() == "Field" && previous.lock() == field.PlayerRuntime()->Resource("MP").lock());
    CHECK(field.mPlayer->GetStatus()->hp == 60 && gauge("PlayerMP")->Ratio() == .79f);
    // スロット名に依存せず、同じ部品の参照先をプレビュー中に差し替えられる。
    auto draft = layout;
    draft.slots.at(0).id = "HealthBar";
    draft.slots.at(1).widget->source->resource = "Unknown";
    draft.slots.at(2).widget->source = draft.slots.at(0).widget->source;
    field.Hud().SetLayout(draft, root);
    CHECK(!gauge("PlayerHP") && gauge("HealthBar")->Ratio() == .6f);
    CHECK(!gauge("PlayerMP")->IsVisible() && gauge("MagicCooldown")->Ratio() == .6f);
    field.Hud().SetLayout(layout, root);
    CHECK(gauge("PlayerMP")->IsVisible() && gauge("PlayerMP")->Ratio() == .79f);
    CHECK(gauge("MagicCooldown")->Ratio() == .25f);
    field.mPlayer->SetInt("maxHp", 0);
    field.Tick(.01f);
    CHECK(!field.mPlayer->IsDefeated() && !gauge("PlayerHP")->IsVisible());
    CHECK(gauge("PlayerMP")->IsVisible() && gauge("MagicCooldown")->IsVisible());
    field.mPlayer->SetInt("maxHp", 100);
    field.Tick(.01f);
    CHECK(gauge("PlayerHP")->IsVisible() && gauge("PlayerHP")->Ratio() == .6f);
    field.mPlayer->Despawn();
    field.Tick(.1f);
    CHECK(!gauge("PlayerHP")->IsVisible() && !gauge("PlayerMP")->IsVisible());
    field.Unload();
    CHECK(previous.expired());

    field.Init({&app});
    field.Hud().SetLayout(layout, root);
    field.Tick(.1f);
    CHECK(gauge("PlayerHP")->IsVisible() && gauge("PlayerHP")->Ratio() == 1);
    CHECK(gauge("PlayerMP")->Ratio() == 1 && gauge("MagicCooldown")->Ratio() == 1);
    int deaths = 0;
    field.ConnectSlot("Character.Died", [&](const Event& event) {
        CHECK(std::get<std::string>(event.payload.at("role")) == "Player");
        CHECK(event.source.instanceId == field.mPlayer->GetTargetHandle().InstanceId());
        ++deaths;
    });
    field.mPlayer->ReceiveHit({{"damage", 70}});
    cast();
    field.mPlayer->ReceiveHit({{"damage", 30}});
    field.Tick(.5f);
    CHECK(deaths == 1);
    CHECK(field.mPlayer->IsDefeated() && gauge("PlayerHP")->Ratio() == 0);
    CHECK(field.PlayerRuntime()->Machine().Current() == "Dead");
    field.Tick(.1f);
    CHECK(field.PlayerRuntime()->Machine().Current() == "Dead");
    CHECK(gauge("PlayerMP")->Ratio() == .75f);
    field.Unload();
}

void CheckCastLab(toy::Application& app)
{
    using namespace character_designer;
    namespace rt = toy::kit::runtime;
    const Project game{"Game/OniTaiji"};
    auto data = character::ReadCharacter(game.game / "KitGear/Characters/MagakageBoss.json");
    auto& bolt = data.AddAction<CastDesc>();
    bolt.id = "Test.Bolt";
    bolt.projectile = "BlackFireball";
    bolt.waves = 3;
    bolt.interval = .01f;
    bolt.timing = CastSeconds{"charge", "release", .12f, .1f, .4f};
    const auto hero = character::ReadCharacter(game.game / "KitGear/Characters/Momotaro.json");
    const auto graph = rt::ReadDefinition(game.game / "KitGear/StateGraphs/MagakageBoss.json");
    RuntimePreview test(app, game, data, graph, hero, Vector3(0, 0, 8), "", true);
    const auto tick = [&](float dt)
    {
        test.Update(dt);
        app.GetActorManager()->Update(dt, false);
        app.GetPhysWorld()->Step();
    };
    tick(.02f);
    test.QueueSample("OniTaiji.ShadowEcho");
    tick(.02f);
    CHECK(test.Cast() && test.Cast()->waves == 3 && test.Cast()->phase == rt::CastPhase::Charging);
    CHECK(test.Body().GetInt("OniTaiji.ShadowArt").value_or(0) == 3);
    test.Body().ReceiveHit({{"damage", 1}});
    CHECK(test.Cast() && !test.Cast()->emitted);
    test.CancelSample(test.Actions().Active().begin()->first);
    tick(.02f);
    CHECK(!test.Cast() && test.Body().GetInt("OniTaiji.ShadowArt").value_or(-1) == 0);
    test.QueueSample("Test.Bolt");
    // 被弾後の行動再開を待つ。敵の意思決定が止まっている間も中断は処理される。
    for (int i = 0; i < 60 && !test.Cast(); ++i)
    {
        tick(.02f);
    }
    CHECK(test.Cast() && test.Cast()->emitted == 0);
    CHECK(test.Actions().Active().begin()->second.run.id == "Test.Bolt");
    const auto aim = test.Cast()->aim;
    test.MoveTarget(Vector3(6, 0, 1));
    test.SetTargetPresent(false);
    tick(.15f);
    CHECK(test.Cast() && test.Cast()->emitted == 3 && (test.Cast()->aim - aim).LengthSq() < .0001f);
    DrawPreview([&]
    {
        bool top = true;
        test.Controls(top);
    });
    tick(.05f);
    CHECK(test.Cast() && test.Cast()->emitted == 3 && test.Cast()->phase == rt::CastPhase::Recovery);
    test.Body().ReceiveHit({{"damage", 1}});
    CHECK(!test.Cast() && test.Actions().History().back().reason == "Damage");
}

void CheckAttackPatterns(toy::Application& app)
{
    namespace rt = toy::kit::runtime;
    using namespace toy::kit::character;
    const auto hero = ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json");
    Character target(&app, MakePlayerCreateInfo(hero));
    const auto check = [&](const std::string& id, float distance, const std::vector<std::string>& expected)
    {
        const auto data = ReadCharacter("Game/OniTaiji/KitGear/Characters/" + id + ".json");
        const auto graph = rt::ReadDefinition("Game/OniTaiji/KitGear/StateGraphs/" + id + ".json");
        const auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), data);
        const auto& registry = resolver.registry;
        const auto battle = std::ranges::find_if(graph.states, [](const auto& row) { return row.id == "Battle"; });
        CHECK(battle != graph.states.end());
        auto row = *battle;
        const auto slots = registry.behaviors.at(row.behavior).ResolveActions(row.actionBindings);
        std::vector<int> frames;
        for (const auto* language : {"Lua", "C++"})
        {
            Character body(&app, MakeCharacterCreateInfo(data));
            target.SetPosition(body.GetPosition() + Vector3(0, 0, distance));
            row.implementation = language;
            auto behavior = ResolveBehavior(resolver, row, id);
            CHECK(behavior->PrepareEnter().empty());
            action_tests::Counters counts;
            rt::ActionController controller;
            rt::BehaviorContext ctx{body, target.GetTargetHandle(), controller, "Battle"};
            ctx.actionSlots = slots.slots;
            ctx.allowed = slots.ids;
            ctx.parameters = registry.ResolveParameters(row);
            ctx.traits["meleeReach"] = 3;
            if (id == "Rasetsumaru")
            {
                ctx.traits["healthRatio"] = .6f;
            }
            // 固定長の代役で技の演出から判断の順番と時刻を切り離す。
            for (const auto& action : slots.ids)
            {
                controller.actions.emplace(action, action_tests::Spell(counts, action));
                controller.actions.at(action).argument = registry.actions.at(action).argument;
            }
            std::vector<std::string> attacks;
            std::vector<int> times;
            int frame{};
            const bool phased = id == "Rasetsumaru";
            if (phased)
            {
                // 初回の咆哮を拒否し、20 Hz で 0.15 秒後に再試行する。
                controller.actions.at("OniTaiji.Roar").canStart = [&](const auto&, const auto&)
                {
                    return frame > 0;
                };
            }
            ctx.onResult = [&](const auto& action, auto result, auto)
            {
                if (phased && frame == 0)
                {
                    CHECK(action == "OniTaiji.Roar" && result == rt::ActionResult::Rejected);
                    return;
                }
                CHECK(result == rt::ActionResult::Started);
                if (action == "ToyKit.Melee" || action.starts_with("OniTaiji."))
                {
                    attacks.push_back(action);
                    times.push_back(frame);
                }
            };
            behavior->Lifecycle(ctx, rt::Phase::Enter);
            for (; frame < 1200 && attacks.size() < expected.size(); ++frame)
            {
                if (id == "Rasetsumaru" && attacks.size() == 2)
                {
                    target.SetPosition(body.GetPosition() + Vector3(0, 0, 4));
                }
                behavior->Tick(ctx, phased && attacks.empty() ? .05f : 1.f / 60);
                CHECK(behavior->Diagnostic().empty());
                controller.Leave(body, "Battle", false, "Exit");
            }
            CHECK(attacks == expected);
            CHECK(!phased || times.front() == 3);
            CHECK(frames.empty() || times == frames);
            frames = times;
        }
    };
    check("Rasetsumaru", 7, {"OniTaiji.Roar", "OniTaiji.LeapSmash", "OniTaiji.Sweep",
        "OniTaiji.FuryCombo", "OniTaiji.OverheadSmash"});
    check("Sarukichi", 1.8f, {"OniTaiji.SpinSweep", "OniTaiji.Overhead", "OniTaiji.SpinSweep"});
    check("SarukichiCompanion", 1.5f, {"OniTaiji.SpinSweep", "OniTaiji.TripleThrust", "OniTaiji.SpinSweep"});
    check("MagakageBoss", 8, {"OniTaiji.BlackFireball", "OniTaiji.ShadowDrain", "OniTaiji.ShadowEcho",
        "OniTaiji.ShadowCurse", "OniTaiji.BlackFireball"});
    check("CalamityAwakened", 4, {"OniTaiji.WingVolley", "OniTaiji.CoreBeam", "ToyKit.Melee", "OniTaiji.WingVolley"});
    check("CalamityAwakened", 8, {"OniTaiji.WingVolley", "OniTaiji.CoreBeam", "OniTaiji.WingVolley"});
}

void CheckLeapWarnings(toy::Application& app)
{
    namespace rt = toy::kit::runtime;
    using namespace toy::kit::character;
    const auto data = ReadCharacter("Game/OniTaiji/KitGear/Characters/Rasetsumaru.json");
    const auto desc = MakeEnemyCreateInfo(data, EnemyTargeting::Fixed);
    Character first(&app, desc);
    Character second(&app, desc);
    Character target(&app, MakePlayerCreateInfo(ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json")));
    const std::string id = "OniTaiji.LeapSmash";
    const auto warnings = [&] { return target.GetInt("OniTaiji.LeapTarget").value_or(0); };
    rt::CharacterRegistry registry;
    registry.RegisterProject("OniTaiji", data);
    rt::ActionController controller;
    controller.actions = registry.actions;
    rt::BehaviorContext ctx{first, target.GetTargetHandle(), controller};
    ctx.owner = "Battle";
    ctx.allowed = {id};
    target.SetPosition(Vector3(0, 0, 8));
    CHECK(!ctx.Request(id).handle && warnings() == 0);
    target.SetPosition(Vector3(0, 0, 6));
    const auto run = ctx.Request(id);
    CHECK(run.handle && warnings() == 1);
    auto other = registry.actions.at(id).create();
    CHECK(other->TryStart(second, {.target = &target}) && warnings() == 2);
    CHECK(ctx.Cancel(run.handle) && warnings() == 1);
    other->Finish(second, {.status = rt::ActionStatus::Cancelled});
    CHECK(warnings() == 0);
    CHECK(ctx.Request(id).handle && warnings() == 1);
    controller.Leave(first, ctx.owner, false, "Exit");
    CHECK(warnings() == 0 && !first.IsAttacking());
    for (bool lethal : {false, true})
    {
        const auto next = ctx.Request(id);
        CHECK(next.handle && warnings() == 1);
        controller.Damaged(first, lethal);
        CHECK(ctx.Status(next.handle).reason == (lethal ? "Death" : "Damage"));
        CHECK(warnings() == 0 && !first.IsAttackColliderActive());
    }
}

void CheckRoarPreview(toy::Application& app, bool lab)
{
    using namespace character_designer;
    const Project game{"Game/OniTaiji"};
    const auto data = character::ReadCharacter(game.game / "KitGear/Characters/Rasetsumaru.json");
    const auto hero = character::ReadCharacter(game.game / "KitGear/Characters/Momotaro.json");
    const auto graph = toy::kit::runtime::ReadDefinition(game.game / "KitGear/StateGraphs/Rasetsumaru.json");
    int events{}, received{};
    RuntimePreview test(app, game, data, graph, hero, Vector3(0, 0, 12), lab ? "" : "OniTaiji.Roar", lab);
    test.Body().OnAttackReceived().Connect([&received](const auto&)
    {
        ++received;
    });
    test.Body().OnAttackActive().Connect([&events](const auto& event)
    {
        CHECK(event.clipIndex == 5);
        ++events;
    });
    if (lab)
    {
        test.QueueSample("OniTaiji.Roar");
    }
    const float dt = lab ? 1.f / 20.f : 1.f / 60.f;
    for (int i = 0; i < 5; ++i)
    {
        test.Update(dt);
        app.GetActorManager()->Update(dt, false);
        CHECK(test.Body().IsAttacking() && !test.Body().IsAttackColliderActive());
        test.Body().ReceiveHit({{"damage", 1}});
        CHECK(received == 0);
        CHECK(test.Body().MotionPlayer()->CurrentClip() == 5);
    }
    CHECK(events == 1 && !test.Actions().Active().empty());
    test.CancelSample(test.Actions().Active().begin()->first);
    test.Update(dt);
    CHECK(!test.Body().IsAttacking() && test.Actions().Active().empty());
    test.Body().ReceiveHit({{"damage", 1}});
    CHECK(received == 1);
}

void CheckLeapPreview(toy::Application& app, bool lab)
{
    using namespace character_designer;
    namespace rt = toy::kit::runtime;
    const Project game{"Game/OniTaiji"};
    auto data = character::ReadCharacter(game.game / "KitGear/Characters/Rasetsumaru.json");
    const auto hero = character::ReadCharacter(game.game / "KitGear/Characters/Momotaro.json");
    const auto graph = rt::ReadDefinition(game.game / "KitGear/StateGraphs/Rasetsumaru.json");
    auto copy = *data.FindAction<LeapAttackDesc>();
    copy.id = "Test.Leap";
    data.actions.emplace_back(copy);
    const auto saved = character::ParseCharacter(character::CharacterJson(data));
    CHECK(saved.actions == data.actions);
    RuntimePreview test(app, game, saved, graph, hero, Vector3(0, 0, 6), lab ? "" : copy.id, lab);
    if (lab)
    {
        test.QueueSample("OniTaiji.LeapSmash");
    }
    test.Update(.02f);
    const auto leap = test.Leap();
    CHECK(leap && test.Body().MotionPlayer()->CurrentClip() == 8);
    CHECK(test.TargetBody().GetInt("OniTaiji.LeapTarget").value_or(0) == (lab ? 1 : 0));
    test.MoveTarget(Vector3(6, 0, 0));
    test.Update(.02f);
    CHECK(test.Leap() && (test.Leap()->destination - leap->destination).LengthSq() < .001f);
    DrawPreview([&]
    {
        bool top = true;
        test.Controls(top);
    });
    test.CancelSample(test.Actions().Active().begin()->first);
    test.Update(.02f);
    CHECK(!test.Leap() && !test.Body().IsAttacking());
    CHECK(test.TargetBody().GetInt("OniTaiji.LeapTarget").value_or(0) == 0);
}

void CheckMeleePreview(toy::Application& app)
{
    using namespace character_designer;
    namespace rt = toy::kit::runtime;
    const Project game{"Game/OniTaiji"};
    auto data = character::ReadCharacter(game.game / "KitGear/Characters/Sarukichi.json");
    const auto row = std::ranges::find(data.actions, "OniTaiji.Overhead", ActionId);
    CHECK(row != data.actions.end());
    auto copy = std::get<WindowMeleeDesc>(*row);
    copy.id = "Test.Duplicate";
    data.actions.emplace_back(copy);
    const auto saved = character::ParseCharacter(character::CharacterJson(data));
    CHECK(saved.actions == data.actions);
    const auto hero = character::ReadCharacter(game.game / "KitGear/Characters/Momotaro.json");
    const auto graph = rt::ReadDefinition(game.game / "KitGear/StateGraphs/Sarukichi.json");
    RuntimePreview test(app, game, saved, graph, hero, Vector3(0, 0, 2.5f), copy.id);
    CHECK(test.Actions().actions.at(copy.id).description == copy.description);
    CHECK(test.Body().MotionPlayer()->CurrentClip() == 5);
    for (int i = 0; i < 240 && test.Actions().History().empty(); ++i)
    {
        test.Update(1.f / 60.f);
        app.GetActorManager()->Update(1.f / 60.f, false);
        app.GetPhysWorld()->Step();
    }
    CHECK(!test.Actions().History().empty());
    CHECK(test.Actions().History().back().status == rt::ActionStatus::Completed);
    CHECK(std::abs(test.Body().GetPosition().z - 1.f) < .001f);
}

void CheckBossCast(toy::Application& app, int index, int hz)
{
    using namespace character_designer;
    namespace rt = toy::kit::runtime;
    const Project game{"Game/OniTaiji"};
    const std::string boss = index < 4 ? "MagakageBoss" : "CalamityAwakened";
    const char* names[]{"BlackFireball", "ShadowDrain", "ShadowEcho", "ShadowCurse", "WingVolley", "CoreBeam"};
    const auto id = std::string("OniTaiji.") + names[index];
    const auto data = character::ReadCharacter(game.game / ("KitGear/Characters/" + boss + ".json"));
    const auto hero = character::ReadCharacter(game.game / "KitGear/Characters/Momotaro.json");
    const auto graph = rt::ReadDefinition(game.game / ("KitGear/StateGraphs/" + boss + ".json"));
    RuntimePreview test(app, game, data, graph, hero, Vector3(0, 0, 8), id, false);
    auto& body = test.Body();
    CHECK(test.Actions().actions.at(id).preset == "Cast");
    const auto key = index < 4 ? "OniTaiji.ShadowArt" : "OniTaiji.CalamityAttack";
    const auto dt = 1.f / hz;
    int frames{};
    float peak{};
    bool released{};
    do
    {
        test.Update(dt);
        app.GetActorManager()->Update(dt, false);
        app.GetPhysWorld()->Step();
        ++frames;
        if (test.Actions().Active().empty())
        {
            break;
        }
        const auto cast = test.Cast();
        CHECK(cast && cast->normalized == (index >= 4));
        const int waves[]{1, 1, 3, 1, 3, 0};
        CHECK(cast->waves == waves[index]);
        if (index == 4)
        {
            // 終端で待機に戻ると再生時刻は 0 に戻る。発射済みの波は取り消さない。
            peak = std::max(peak, cast->time);
            const int count = (peak >= .35f) + (peak >= .35f + .16f) + (peak >= .35f + .32f);
            CHECK(cast->emitted == count);
        }
        CHECK(body.GetInt(key).value_or(0) == (index < 4 ? index + 1 : index - 3));
        if (index < 4 && body.MotionPlayer()->CurrentClip() == data.motions.custom.at("release") && !released)
        {
            const float windup[]{1.1f, 1.3f, 1.1f, 1.6f};
            CHECK(std::abs(dt * frames - windup[index]) <= 2.1f * dt);
            released = true;
        }
    } while (frames < hz * 10);
    CHECK(!test.Actions().History().empty());
    CHECK(test.Actions().History().back().status == rt::ActionStatus::Completed);
    CHECK(body.GetInt(key).value_or(-1) == 0);
    if (index < 4)
    {
        const float end[]{1.5f, 1.7f, 2.3f, 2.f};
        CHECK(released && std::abs(dt * frames - end[index]) <= 2.1f * dt);
    }
}

void CheckGuardPreview(toy::Application& app, bool lab)
{
    using namespace character_designer;
    namespace rt = toy::kit::runtime;
    const Project game{"Game/OniTaiji"};
    auto hero = character::ReadCharacter(game.game / "KitGear/Characters/Momotaro.json");
    hero.motions.custom["guard"] = 1;
    auto& shield = hero.AddAction<GuardDesc>();
    shield.id = "Test.Shield";
    shield.reduction = 1.f;
    shield.startup = 0.f;
    const auto graph = rt::ReadDefinition(game.game / "KitGear/StateGraphs/Momotaro.json");
    RuntimePreview test(app, game, hero, graph, hero, Vector3(0, 0, 4), lab ? "" : "Test.Shield", lab);
    auto& body = test.Body();
    const auto tick = [&]
    {
        test.Update(.025f);
        app.GetActorManager()->Update(.025f, false);
        app.GetPhysWorld()->Step();
    };
    for (int i = 0; i < 4; ++i)
    {
        app.GetActorManager()->Update(.025f, false);
        app.GetPhysWorld()->Step();
    }
    CHECK(body.IsGrounded());
    body.SetInt("defense", 2);
    int guards{}, contacts{}, damageEvents{};
    body.OnGuarded().Connect([&](const GuardedEvent& event)
    {
        ++guards;
        CHECK(event.incoming == 20 && event.reduced == (lab ? 5 : 0));
    });
    body.OnAttackReceived().Connect([&](const auto&) { ++contacts; });
    body.OnDamaged().Connect([&](const DamageEvent& event)
    {
        ++damageEvents;
        CHECK(event.guarded == (damageEvents <= 2 || damageEvents == 6));
    });
    if (lab)
    {
        test.QueueSample("ToyKit.Guard");
    }
    tick();
    CHECK(body.InspectGuard() && body.InspectGuard()->ready == !lab);
    for (int i = 0; i < 5; ++i)
    {
        tick();
    }
    CHECK(body.InspectGuard() && body.InspectGuard()->ready);
    CHECK(body.MotionPlayer()->CurrentClip() == 1);
    const int hp = body.GetStatus()->hp;
    const auto forward = body.InspectGuard()->forward;
    const Vector3 side(forward.z, 0, -forward.x);
    test.SimulateHit(forward);
    test.SimulateHit(forward * .5f + side * std::sqrt(.75f));
    CHECK(guards == 2 && contacts == 2 && damageEvents == (lab ? 2 : 0));
    CHECK(body.GetStatus()->hp == hp - (lab ? 6 : 0));
    tick();
    CHECK(body.IsGuarding());
    DrawPreview([&]
    {
        bool top = true;
        test.Controls(top);
    });
    if (lab)
    {
        test.SimulateHit(forward * -1.f);
        CHECK(guards == 2 && contacts == 3 && damageEvents == 3);
    }
    else
    {
        test.CancelSample(test.Actions().Active().begin()->first);
    }
    tick();
    CHECK(!body.IsGuarding());
    if (lab)
    {
        // 通常被弾後はノックバックが終わるまで再び構えられない。
        const auto recover = [&]
        {
            for (int i = 0; i < 10; ++i)
            {
                tick();
            }
            CHECK(body.IsMovable());
        };
        recover();
        test.QueueSample("ToyKit.Guard");
        tick();
        CHECK(body.IsGuarding());
        test.SimulateHit(forward);
        CHECK(guards == 2 && damageEvents == 4 && !body.IsGuarding());

        const auto ready = [&]
        {
            recover();
            test.QueueSample("ToyKit.Guard");
            for (int i = 0; i < 6; ++i)
            {
                tick();
            }
            CHECK(body.InspectGuard() && body.InspectGuard()->ready);
        };
        ready();
        body.ReceiveHit({{"damage", 1}});
        CHECK(guards == 2 && damageEvents == 5 && !body.IsGuarding());
        ready();
        body.SetInt("hp", 1);
        test.SimulateHit(body.InspectGuard()->forward);
        CHECK(guards == 3 && damageEvents == 6 && body.IsDefeated() && !body.IsGuarding());
        CHECK(test.Actions().History().back().reason == "Death");
    }
}

void CheckDodgePreview(toy::Application& app, bool lab)
{
    using namespace character_designer;
    namespace rt = toy::kit::runtime;
    const Project game{"Game/OniTaiji"};
    auto hero = character::ReadCharacter(game.game / "KitGear/Characters/Momotaro.json");
    auto& dodge = hero.AddAction<DodgeDesc>();
    dodge.id = "Test.Roll";
    dodge.invulnerable = DodgeWindow{0.f, .1f};
    const auto graph = rt::ReadDefinition(game.game / "KitGear/StateGraphs/Momotaro.json");
    RuntimePreview test(app, game, hero, graph, hero, Vector3(0, 0, 4), lab ? "" : "Test.Roll", lab);
    auto& body = test.Body();
    const auto tick = [&]
    {
        test.Update(.025f);
        app.GetActorManager()->Update(.025f, false);
        app.GetPhysWorld()->Step();
    };
    for (int i = 0; i < 4; ++i)
    {
        app.GetActorManager()->Update(.025f, false);
        app.GetPhysWorld()->Step();
    }
    CHECK(body.IsGrounded());
    auto* renderer = app.GetRenderer();
    const auto view = renderer->GetViewMatrix(), projection = renderer->GetProjectionMatrix();
    renderer->SetViewMatrix(Matrix4::CreateLookAt(Vector3(0, 3, -6), Vector3(0, 1, 3), Vector3::UnitY));
    renderer->SetProjectionMatrix(Matrix4::CreatePerspectiveFOV(Math::ToRadians(60.f), 1280, 720, .1f, 100.f));
    CHECK(body.TryLockOnTarget());
    renderer->SetViewMatrix(view);
    renderer->SetProjectionMatrix(projection);
    if (lab)
    {
        test.QueueSample("Test.Roll");
    }
    tick();
    CHECK(test.Dodge() && test.Dodge()->protectedNow);
    CHECK(body.MotionPlayer()->CurrentClip() == hero.ResolveMotions().lockOnMove);
    const int hp = body.GetStatus()->hp;
    body.ReceiveHit({{"damage", 1}});
    CHECK(body.GetStatus()->hp == hp);
    DrawPreview([&]
    {
        bool top = true;
        test.Controls(top);
    });
    for (int i = 0; i < 10; ++i)
    {
        tick();
    }
    CHECK(test.Dodge() && test.Dodge()->recovering && !test.Dodge()->protectedNow);
    CHECK(std::abs(body.GetPosition().x - 2.f) < .002f);
    if (lab)
    {
        body.ReceiveHit({{"damage", 1}});
        CHECK(body.GetStatus()->hp < hp && !test.Dodge());
        CHECK(test.Actions().History().back().reason == "Damage");
    }
    else
    {
        for (int i = 0; i < 5; ++i)
        {
            tick();
        }
        CHECK(body.IsTargetLocked() && !test.Dodge());
        CHECK(body.MotionPlayer()->CurrentClip() == hero.ResolveMotions().battleIdle);
        CHECK(test.Actions().History().back().reason == "dodged");
        body.ReleaseTarget();
        tick();
        body.ApplyMovementInput(toy::InputState::FromPressed({toy::Button::LeftStickRight}));
        CHECK(body.IsMoving());
    }
}

void CheckMoveToGraph(toy::Application& app)
{
    namespace rt = toy::kit::runtime;
    const auto data = character::ReadCharacter("Game/OniTaiji/KitGear/Characters/Noriko.json");
    toy::Actor floor(&app);
    auto* ground = floor.CreateComponent<toy::ColliderComponent>();
    ground->SetFlags(toy::C_GROUND);
    ground->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-8, -1, -8), Vector3(8, 0, 8));
    floor.ComputeWorldTransform();
    auto resolver = rt::CharacterResolver::ForRuntime(DefinitionPaths(*app.GetAssetManager()), data);
    auto& spec = resolver.registry.behaviors["Test.Approach"];
    spec.requiredActions = {"ToyKit.MoveTo"};
    spec.script = "Approach.lua";
    spec.draftSource = R"lua(return {
        onEnter=function(self,ctx)
            local result, h = ctx:request("ToyKit.MoveTo", {x=0,z=3})
            assert(result == "Started" and h)
            self.move = h
        end,
        onTick=function(self,ctx)
            local status, elapsed, reason = ctx:status(self.move)
            if status == "Completed" and reason == "arrived" then
                ctx:setInt("atGate", 1)
            end
        end
    })lua";
    resolver.registry.conditions["Test.AtGate"] = [](const rt::Observation& observation)
    {
        return observation.body.GetInt("atGate") == 1;
    };
    rt::StateGraph graph{data.stateGraph, "Wait",
        {{"Wait", "ToyKit.Idle"}, {"Approach", "Test.Approach", {}, {}, "Lua"}, {"Talk", "ToyKit.Idle"}},
        {{"Approach", "Talk", "Test.AtGate"}}};
    rt::CharacterRuntime npc(&app, ResolveCharacter(resolver, data, &graph), {}, nullptr);
    auto tick = [&]
    {
        npc.Update(.05f);
        app.GetActorManager()->Update(.05f, false);
        app.GetPhysWorld()->Step();
    };
    for (int i = 0; i < 10; ++i)
    {
        tick();
    }
    npc.Request({rt::Operation::Change, "Approach"});
    for (int i = 0; i < 60 && npc.Machine().Current() != "Talk"; ++i)
    {
        tick();
    }
    CHECK(npc.Machine().Current() == "Talk");
    CHECK(std::abs(npc.GetBody().GetPosition().z - 2.8f) < .001f);
    CHECK(npc.Actions().History().size() == 1);
}

void CheckMoveToPreview(toy::Application& app, const std::string& name, bool lab)
{
    using namespace character_designer;
    namespace rt = toy::kit::runtime;
    const Project game{"Game/OniTaiji"};
    auto actor = character::ReadCharacter(game.game / "KitGear/Characters" / (name + ".json"));
    actor.actions.emplace_back(PresetActionDesc{"Test.Go", "MoveTo"});
    auto graph = rt::ReadDefinition(game.game / "KitGear/StateGraphs" / (name + ".json"));
    RuntimePreview test(app, game, actor, graph, actor, Vector3(0, 0, 6), lab ? "" : "Test.Go", lab);
    const auto tick = [&]
    {
        constexpr float kStep{1.f / 60.f};
        test.Update(kStep);
        app.GetActorManager()->Update(kStep, false);
        app.GetPhysWorld()->Step();
    };
    for (int i = 0; i < 20; ++i)
    {
        tick();
    }
    CHECK(test.Body().IsGrounded());
    if (lab)
    {
        test.QueueSample("Test.Go");
        tick();
    }
    CHECK(test.Actions().Active().size() == 1);
    CHECK(test.Destination() && test.Destination()->x == 2.f);
    DrawPreview([&]
    {
        bool top = true;
        test.Controls(top);
    });
    for (int i = 0; i < 120; ++i)
    {
        tick();
    }
    const auto& history = test.Actions().History();
    CHECK(history.size() == 1 && history.back().id == "Test.Go");
    CHECK(history.back().reason == "arrived");
    CHECK(std::abs(test.Body().GetPosition().x - 1.8f) < .001f);
    if (lab)
    {
        test.QueueSample("Preview.Stride");
        tick();
        CHECK(test.Actions().Active().size() == 1);
    }
}
} // namespace

void gameplay::CheckCombat(toy::Application& app)
{
    for (int hz : {20, 60})
    {
        CheckSwordSwing(app, hz, false);
        app.GetActorManager()->Finalize();
        CheckSwordSwing(app, hz, true);
        app.GetActorManager()->Finalize();
    }
    CheckDodge(app);
    app.GetActorManager()->Finalize();
    CheckMoveTo(app);
    app.GetActorManager()->Finalize();
    for (int hz : {20, 60})
    {
        for (int index = 0; index < 6; ++index)
        {
            CheckBossCast(app, index, hz);
            app.GetActorManager()->Finalize();
        }
    }
    CheckCastLab(app);
    app.GetActorManager()->Finalize();
    CheckCombatHeal(app);
    CheckAreaAttack(app);
    CheckKiting(app);
    app.GetActorManager()->Finalize();
    CheckReactions(app);
    app.GetActorManager()->Finalize();
    CheckGuard(app);
    app.GetActorManager()->Finalize();
    CheckGuardPreview(app, false);
    app.GetActorManager()->Finalize();
    CheckGuardPreview(app, true);
    app.GetActorManager()->Finalize();
    CheckDodgePreview(app, false);
    app.GetActorManager()->Finalize();
    CheckDodgePreview(app, true);
    app.GetActorManager()->Finalize();
    CheckMoveToGraph(app);
    app.GetActorManager()->Finalize();
    CheckMoveToPreview(app, "Noriko", false);
    app.GetActorManager()->Finalize();
    CheckMoveToPreview(app, "Momotaro", true);
    app.GetActorManager()->Finalize();
    CheckMoveToPreview(app, "SarukichiCompanion", false);
    app.GetActorManager()->Finalize();
    for (int hz : {20, 60})
    {
        CheckBossMelee(app, "OniTaiji.Overhead", 5, hz);
        app.GetActorManager()->Finalize();
        CheckBossMelee(app, "OniTaiji.Overhead", 5, hz, 2.f, .5f);
        app.GetActorManager()->Finalize();
        CheckBossMelee(app, "OniTaiji.Overhead", 5, hz, 4.f, 1.f);
        app.GetActorManager()->Finalize();
        CheckBossMelee(app, "OniTaiji.Overhead", 5, hz, 4.f, 0.f, true);
        app.GetActorManager()->Finalize();
        CheckBossMelee(app, "OniTaiji.Sweep", 3, hz);
        app.GetActorManager()->Finalize();
        CheckBossMelee(app, "OniTaiji.OverheadSmash", 4, hz);
        app.GetActorManager()->Finalize();
        for (float distance : {3.f, 6.f, 7.f})
        {
            CheckBossMelee(app, "OniTaiji.LeapSmash", 8, hz, distance);
            app.GetActorManager()->Finalize();
        }
        CheckBossMelee(app, "OniTaiji.LeapSmash", 8, hz, 7.f, 0.f, true);
        app.GetActorManager()->Finalize();
        CheckBossMelee(app, "OniTaiji.FuryCombo", 6, hz);
        app.GetActorManager()->Finalize();
    }
    CheckAttackPatterns(app);
    CheckLeapWarnings(app);
    app.GetActorManager()->Finalize();
    CheckRoarPreview(app, false);
    CheckRoarPreview(app, true);
    CheckLeapPreview(app, false);
    app.GetActorManager()->Finalize();
    CheckLeapPreview(app, true);
    app.GetActorManager()->Finalize();
    CheckMeleePreview(app);
    app.GetActorManager()->Finalize();
    CheckWindowMelee(app);
    app.GetActorManager()->Finalize();
    CheckPlayerCombat(app);
    app.GetActorManager()->Finalize();
}
