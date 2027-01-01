#include "CharacterRendering.h"
#include "ActionLifecycle.h"
#if TOY_ENABLE_OPENGL
#include "glad/glad.h"
#include "Render/GL/GLTextureGPU.h"
#endif
#include "KitCore/Audio.h"
#include "KitUI/DetailListActor.h"
#include "KitCharacter/Behavior/StateGraphJson.h"
#include "KitCharacter/Asset/CharacterAsset.h"
#include "KitObject/ObjectJson.h"
#include "KitObject/StaticObject.h"
#include "KitLight/LocalLightRuntime.h"
#include "KitProjectile/ProjectileJson.h"
#include "KitProjectile/ProjectileEffect.h"
#include "KitProjectile/ProjectileResolver.h"
#include "Engine/Core/Application.h"
#include "KitCore/DefinitionPaths.h"
#include "KitParticle/ParticleRuntime.h"
#include "KitParticle/ParticleJson.h"
#include "KitUI/HUD/HudJson.h"
#include "../../Game/ProjectData.h"
#include <fstream>
#include "KitCharacter/Module/CharacterModule.h"
#include "Graphics/Mesh/UnlitMeshComponent.h"
#include "FieldSmoke.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Light/SpotLightComponent.h"
#include "KitCore/ProjectPaths.h"
#include "KitGameplay/TargetSelector.h"
#include "Graphics/Billboard/TextBillboardComponent.h"
#include "Graphics/Sprite/GroundConformSpriteComponent.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "Environment/WeatherOverlayComponent.h"
#include "Environment/EnvironmentSystem.h"
// ビルド先で実行し、OniTaiji の実際の Player と Designer の両方を検証する。
#include "TestSupport.h"
#include "TestBody.h"
#include "ToyKit.h"
#include "KitCharacter/Actions/AttackAction.h"
#include "../../ToyKitGear/Apps/ProjectileDesigner/Editor.h"
#include "KitProjectile/ProjectileShots.h"
#include "KitObject/SceneCaptureRuntime.h"
#include "Graphics/Effect/RenderSurfaceComponent.h"
#include "KitScene/CastActor.h"
#include "KitScene/SceneAudio.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/Behavior/CombatSettings.h"
#include "KitSpawn/Spawner.h"
#include <cstdlib>
#include <limits>
#include "KitObject/ObjectRuntime.h"
#include "Asset/Geometry/VertexArray.h"
#include "Physics/PhysWorld.h"
#include "Render/LightingManager.h"
#include "Render/RenderQueue.h"
#include <cstring>
#include "ToyLib.h"
#include "Render/RenderBackendState.h"
#include "../../ToyLib/src/Render/FrameQueueBuilder.h"
#include "../../ToyKitGear/src/GearEditor/Layout/StagePanel.h"
#include "../../ToyKitGear/Apps/CharacterDesigner/RuntimePreview.h"
#include "../../ToyKitGear/Apps/CharacterDesigner/BehaviorDesigner.h"
#include "../../ToyKitGear/Apps/CharacterDesigner/AppearancePanel.h"
#include "../../ToyKitGear/Apps/CharacterDesigner/LightPanel.h"
#include <imgui.h>
#include "../../Game/OniTaiji/src/Field/FieldScene.h"
#include "Physics/BoundingVolumeComponent.h"
#include <iostream>
#include <filesystem>

namespace {
using namespace toy::kit;

struct TestProjectile : Projectile
{
    using Projectile::Projectile;
    using Projectile::GetActor;
    using Projectile::OnUpdate;
};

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
        field.ProcessInput(toy::InputState::FromPressed({toy::Button::L2, toy::Button::X}));
        field.ProcessInput(toy::InputState::FromPressed({toy::Button::L2, toy::Button::X}));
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

void DrawPreview(auto draw)
{
    auto* previous = ImGui::GetCurrentContext();
    auto* ui = ImGui::CreateContext();
    ImGui::SetCurrentContext(ui);
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {800, 900};
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    ImGui::NewFrame();
    ImGui::SetNextWindowSize({640, 800});
    ImGui::Begin("Character preview");
    draw();
    ImGui::End();
    ImGui::Render();
    CHECK(ImGui::GetDrawData()->TotalVtxCount > 0);
    ImGui::DestroyContext(ui);
    ImGui::SetCurrentContext(previous);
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
        body.ApplyMovementInput(toy::InputState::FromPressed({toy::Button::DPadRight}));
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

// Two instances from one registry must have separate cooldowns and cast subscriptions.
void CheckPlayerSkills(toy::Application& app)
{
    namespace rt = toy::kit::runtime;
    const auto momotaro = character::ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json");
    const auto paths = game_entry::ProjectData("Game/OniTaiji");
    auto cache = std::make_shared<rt::CharacterDefinitions>();
    std::weak_ptr<rt::CharacterDefinitions> lifetime = cache;
    auto prepared = ResolveCharacterTemplate(rt::CharacterResolver::ForProject(paths, momotaro, std::move(cache)), momotaro);
    CHECK(lifetime.expired());
    CHECK(prepared.registry.skillProjectiles->contains("Heal"));
    CHECK(prepared.registry.skillProjectiles->at("Heal").particles.flight.id == "Heal");
    rt::CharacterRuntime first(&app, prepared.Instantiate(), {}, nullptr);
    auto firstMp = first.Resource("MP").lock();
    rt::CharacterRuntime second(&app, prepared.Instantiate(), {}, nullptr);
    auto secondMp = second.Resource("MP").lock();
    CHECK(firstMp && secondMp && firstMp != secondMp);
    CHECK(first.GetBody().GetStatus()->hp == 100 && second.GetBody().GetStatus()->hp == 100);
    const auto heal = toy::InputState::FromPressed({toy::Button::L2, toy::Button::X});
    const auto fire = toy::InputState::FromPressed({toy::Button::L2, toy::Button::Y});
    auto& body = first.GetBody();
    {
        TargetEffects visuals;
        visuals.Request("Heal", {});
        CHECK(visuals.Empty());
        visuals.Request("Heal", body.GetTargetHandle());
        visuals.Request("Heal", body.GetTargetHandle());
        visuals.Request("Heal", second.GetBody().GetTargetHandle());
        int created{};
        auto create = [&](const auto& id, const auto& center)
        {
            const auto& asset = prepared.registry.skillProjectiles->at(id);
            ++created;
            return std::make_unique<ProjectileEffect>(app, asset.asset, asset.particles.flight, center);
        };
        visuals.Update(.01f, create);
        visuals.Update(.01f, create);
        CHECK(created == 2 && !visuals.Empty());
        visuals.Clear();
        CHECK(visuals.Empty());
    }
    first.ProcessInput(heal);
    CHECK(!body.IsAttacking() && firstMp->pool.Value() == 100 && firstMp->cooldown.IsReady());
    {
        const auto unknown = static_cast<GameplayEffectType>(999);
        const int maximum = std::numeric_limits<int>::max();
        const std::vector<GameplayEffectDesc> effects{{GameplayEffectType::HealHP, maximum},
                                                      {GameplayEffectType::HealHP, maximum}};
        body.SetInt("hp", 80);
        auto invalid = effects;
        invalid.push_back({unknown, 1});
        CHECK(!effect::Valid(invalid));
        CHECK(effect::CanApply(invalid, body) == effect::Result::InvalidEffects);
        const auto rejected = effect::Apply(invalid, body);
        CHECK(rejected.result == effect::Result::InvalidEffects && rejected.effects.amounts.empty());
        CHECK(effect::CanApply(effects, body) == effect::Result::Success && body.GetStatus()->hp == 80);
        const auto applied = effect::Apply(effects, body);
        CHECK(applied.result == effect::Result::Success && applied.effects.Amount(GameplayEffectType::HealHP) == 20);
        CHECK(body.GetStatus()->hp == 100 && effect::CanApply(effects, body) == effect::Result::NoEffect);
        CHECK(effect::Apply(effects, body).result == effect::Result::NoEffect);

        Inventory bag(ItemCatalog({{.id="Tea", .name="Tea", .use=ItemUseDesc{false, {{GameplayEffectType::HealHP, 5}, {GameplayEffectType::HealHP, 10}}}},
                                   {.id="Rock", .name="Rock"}}));
        CHECK(item_use::Use(bag, "Tea", body).result == ItemUseResult::NotOwned);
        CHECK(bag.Add("Tea") && bag.Add("Rock"));
        CHECK(item_use::Use(bag, "Rock", body).result == ItemUseResult::NotUsable);
        const auto full = item_use::Use(bag, "Tea", body);
        CHECK(full.result == ItemUseResult::NoEffect && full.effects.amounts.empty());
        CHECK(full.effects.Amount(GameplayEffectType::HealHP) == 0);
        body.SetInt("hp", 0);
        CHECK(item_use::Use(bag, "Tea", body).result == ItemUseResult::InvalidTarget);
        body.SetInt("hp", 80);
        const auto combined = item_use::Use(bag, "Tea", body);
        CHECK(combined.result == ItemUseResult::Success && body.GetStatus()->hp == 95);
        CHECK(combined.effects.Amount(GameplayEffectType::HealHP) == 15);
        const auto capped = item_use::Use(bag, "Tea", body);
        CHECK(capped.result == ItemUseResult::Success && body.GetStatus()->hp == 100);
        CHECK(capped.effects.Amount(GameplayEffectType::HealHP) == 5);
        CHECK(bag.Has("Tea") && bag.Has("Rock"));
    }
    first.ProcessInput(toy::InputState::FromPressed({toy::Button::L2, toy::Button::B}));
    CHECK(first.Actions().Active().empty() && !body.IsAttacking() && firstMp->pool.Value() == 100);
    first.ProcessInput(fire);
    CHECK(first.Actions().Active().empty() && firstMp->pool.Value() == 100);
    body.ReceiveHit({{"damage", 70}});
    CHECK(second.GetBody().GetInt("hp") == 100 && !momotaro.parameters.GetInt("hp"));
    first.ProcessInput(heal);
    CHECK(firstMp->pool.Value() == 75 && secondMp->pool.Value() == 100);
    const auto healId = std::get<toy::kit::SkillDesc>(momotaro.actions.at(2)).id;
    CHECK(skill_use::UseFromMenu(first, healId, first.GetBody()).result == SkillUseResult::Busy);
    CHECK(skill_use::CanUseFromMenu(second, healId, second.GetBody()) == SkillUseResult::NoEffect);
    CHECK(skill_use::CanUseFromMenu(second, "Missing", second.GetBody()) == SkillUseResult::NotLearned);
    CHECK(skill_use::UseFromMenu(second, std::get<toy::kit::SkillDesc>(momotaro.actions.at(1)).id, second.GetBody()).result == SkillUseResult::NotUsableFromMenu);
    body.OnAttackActive().Emit({15});
    first.Update(.25f);
    CHECK(body.GetStatus()->hp == 30 && firstMp->pool.Value() == 76);
    body.OnAttackActive().Emit({14});
    first.SetDialogue(true);
    first.SetDialogue(false);
    first.Update(.25f);
    CHECK(first.Actions().Active().empty() && body.GetStatus()->hp == 30);
    first.ProcessInput(heal);
    CHECK(first.Actions().Active().empty() && firstMp->pool.Value() == 77);
    first.Update(3.5f);
    CHECK(firstMp->cooldown.IsReady());
    first.ProcessInput(heal);
    CHECK(firstMp->pool.Value() == 66);
    body.OnAttackActive().Emit({14});
    body.ReceiveHit({{"damage", 1}});
    first.Update(.01f);
    CHECK(body.GetStatus()->hp == 29 && first.Actions().Active().empty());
    CHECK(skill_use::UseFromMenu(first, healId, first.GetBody()).result == SkillUseResult::CoolingDown);
    CHECK(body.GetStatus()->hp == 29);
    CHECK(secondMp->pool.Value() == 100 && secondMp->cooldown.IsReady());

    // 同じ発射型でも、個体へのバインド後に各技の ID と飛翔体を維持する。
    auto spells = momotaro;
    std::get<toy::kit::SkillDesc>(spells.actions.at(1)).projectile = "FireBall";
    auto volley = std::get<toy::kit::SkillDesc>(spells.actions.at(1));
    volley.id = "Test.Volley";
    volley.projectile = "OrbitVolley";
    spells.actions.push_back(volley);
    spells = character::ParseCharacter(character::CharacterJson(spells));
    auto skillsResolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), spells);
    auto& skills = skillsResolver.registry;
    bool checked = false;
    skills.binders.emplace_back([&](auto& bound, auto*, auto&, const auto& data) {
        for (const auto& skill : data.template ActionsOf<toy::kit::SkillDesc>())
        {
            if (skill.type != SkillType::FireProjectile) continue;
            auto instance = bound.actions.at(skill.id).create();
            auto* definition = dynamic_cast<ActionDefinition*>(instance.get());
            CHECK(definition && definition->Id() == skill.id);
        }
        checked = true;
        return rt::CharacterRegistry::Resident{};
    });
    rt::CharacterRuntime caster(&app, ResolveCharacter(skillsResolver, spells), {}, nullptr);
    CHECK(checked);

    // 戦闘時の種類に関係なく、メニューでは定義した効果だけを適用する。
    {
        auto data = momotaro;
        for (auto& binding : data.actions)
        {
            auto& action = std::get<toy::kit::SkillDesc>(binding);
            action.category = SkillCategory::Physical;
            action.usableFromMenu = true;
            action.effects = {{GameplayEffectType::HealHP, 7}};
        }
        rt::CharacterRuntime user(&app, ResolveCharacter(rt::CharacterResolver::ForProject(paths, data), data), {}, nullptr);
        auto& target = user.GetBody();
        target.SetInt("hp", 50);
        const auto mp = user.Resource("MP").lock();
        CHECK(skill_use::UseFromMenu(user, std::get<toy::kit::SkillDesc>(data.actions.at(0)).id, target).effects.Amount(GameplayEffectType::HealHP) == 7);
        CHECK(mp && mp->pool.Value() == 100);
        CHECK(skill_use::UseFromMenu(user, std::get<toy::kit::SkillDesc>(data.actions.at(1)).id, target).effects.Amount(GameplayEffectType::HealHP) == 7);
        CHECK(target.GetStatus()->hp == 64 && mp->pool.Value() == 90);
        CHECK(skill_use::CanUseFromMenu(user, std::get<toy::kit::SkillDesc>(data.actions.at(2)).id, target) == SkillUseResult::CoolingDown);
    }

    // 自分の MP を使って回復した場合も、消費と回復の両方が残る。
    {
        auto data = momotaro;
        auto& action = std::get<toy::kit::SkillDesc>(data.actions.at(2));
        action.cost = 10;
        action.cooldown = 0;
        action.effects = {{GameplayEffectType::HealMP, 3}, {GameplayEffectType::HealMP, 4}};
        CHECK(character::ParseCharacter(character::CharacterJson(data)) == data);
        rt::CharacterRuntime user(&app, ResolveCharacter(rt::CharacterResolver::ForProject(paths, data), data), {}, nullptr);
        auto& target = user.GetBody();
        const auto mp = user.Resource("MP").lock();
        CHECK(mp && target.Resource("MP").lock() == mp);
        CHECK(skill_use::UseFromMenu(user, action.id, target).result == SkillUseResult::NoEffect);
        CHECK(mp->pool.Value() == 100);
        target.SetInt("hp", 50);
        const auto spent = skill_use::UseFromMenu(user, healId, first.GetBody());
        CHECK(spent.result == SkillUseResult::Success && mp->pool.Value() == 90);
        const auto self = skill_use::UseFromMenu(user, action.id, target);
        CHECK(self.effects.Amount(GameplayEffectType::HealMP) == 7 && mp->pool.Value() == 87);
        user.Update(.125f);
        CHECK(mp->pool.Value() == 87.5f);
        const std::vector<GameplayEffectDesc> mixed{{GameplayEffectType::HealHP, 10}, {GameplayEffectType::HealMP, 20}};
        Inventory bag(ItemCatalog({{.id="Mix", .name="Mix", .use=ItemUseDesc{true, mixed}}}));
        CHECK(bag.Add("Mix"));
        target.SetInt("hp", 0);
        CHECK(item_use::Use(bag, "Mix", target).result == ItemUseResult::InvalidTarget);
        CHECK(bag.Has("Mix") && mp->pool.Value() == 87.5f);
        target.SetInt("hp", 50);
        const auto use = item_use::Use(bag, "Mix", target);
        CHECK(use.result == ItemUseResult::Success && !bag.Has("Mix"));
        CHECK(use.effects.Amount(GameplayEffectType::HealMP) == 12.5 && mp->pool.Value() == 100);
        CHECK(use.effects.Amount(GameplayEffectType::HealHP) == 10 && target.GetStatus()->hp == 60);
        const auto partial = effect::Apply(mixed, target);
        CHECK(partial.effects.Amount(GameplayEffectType::HealHP) == 10 && partial.effects.Amount(GameplayEffectType::HealMP) == 0);
        Character unbound(&app, character::MakePlayerCreateInfo(data));
        CHECK(effect::CanApply(action.effects, unbound) == effect::Result::InvalidTarget);
    }

    // Gear の値だけを変え、同じ Lua と C++ で別の回復量・消費・回復速度を再現する。
    auto custom = momotaro;
    custom.resources.at("MP") = {120, 8};
    auto& skill = std::get<toy::kit::SkillDesc>(custom.actions.at(2));
    CHECK(skill.type == toy::kit::SkillType::Heal);
    skill.effects.at(0).amount = 17;
    skill.cost = 20;
    skill.cooldown = 1;
    skill.motion = "shoot";
    custom = character::ParseCharacter(character::CharacterJson(custom));
    rt::CharacterRuntime changed(&app, ResolveCharacter(rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), custom), custom), {}, nullptr);
    const auto resource = changed.Resource("MP").lock();
    CHECK(resource && resource->pool.Value() == 120);
    changed.GetBody().ReceiveHit({{"damage", 70}});
    changed.ProcessInput(heal);
    CHECK(resource->pool.Value() == 100);
    changed.GetBody().OnAttackActive().Emit({15});
    changed.Update(.25f);
    CHECK(changed.GetBody().GetStatus()->hp == 47 && resource->pool.Value() == 102);
    CHECK(resource->cooldown.Progress() == .25f);
    auto costly = momotaro;
    std::get<toy::kit::SkillDesc>(costly.actions.at(2)).cost = 90;
    costly.resources.at("MP").regenPerSecond = 0;
    rt::CharacterRuntime menuCaster(&app, ResolveCharacter(rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), costly), costly), {}, nullptr);
    menuCaster.GetBody().SetInt("hp", 10);
    const auto cast = skill_use::UseFromMenu(menuCaster, healId, menuCaster.GetBody());
    CHECK(cast.result == SkillUseResult::Success && cast.effects.Amount(GameplayEffectType::HealHP) == 30);
    CHECK(menuCaster.Resource("MP").lock()->pool.Value() == 10);
    menuCaster.Update(4.f);
    const auto failed = skill_use::UseFromMenu(menuCaster, healId, menuCaster.GetBody());
    CHECK(failed.result == SkillUseResult::InsufficientResource && failed.effects.amounts.empty());
    CHECK(menuCaster.GetBody().GetStatus()->hp == 40);
    CHECK(secondMp->pool.Value() == 100 && secondMp->cooldown.IsReady());
}

// Compare the requests before actual Actions can consume MP or change the target.
void CheckPlayerInputRequests(const toy::AssetManager& assets, toy::kit::Character& body, const toy::kit::CharacterDesc& player)
{
    namespace rt = toy::kit::runtime;
    using toy::Button;
    // Registration must not start an action. Each request gets a fresh body-bound instance.
    struct TwoFrames final : toy::kit::Action
    {
        std::string Id() const override { return "Probe.TwoFrames"; }
        std::string Description() const override { return "finish on second update"; }
        int remaining = 0;
        void Start() override { remaining = 2; }
        void Update(float) override
        {
            if (--remaining == 0)
            {
                Finish();
            }
        }
    };
    struct Probe final : toy::kit::CharacterModule
    {
        void RegisterActions() override { Action<TwoFrames>(); }
    };
    rt::CharacterRegistry actions;
    toy::kit::CharacterModule::Install<Probe>(actions);
    const auto& spec = actions.actions.at("Probe.TwoFrames");
    CHECK(spec.Ongoing());
    auto first = spec.create();
    auto second = spec.create();
    CHECK(first->TryStart(body, {}) && second->TryStart(body, {}));
    CHECK(first->Update(body, .01f) == rt::ActionStatus::Running);
    CHECK(first->Update(body, .01f) == rt::ActionStatus::Completed);
    CHECK(second->Update(body, .01f) == rt::ActionStatus::Running);

    const auto resolver = rt::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), player);
    auto& registry = resolver.registry;
    CHECK(!registry.actions.contains("ToyKit.Rush") && !registry.actions.contains("ToyKit.ProjectileAttack"));
    CHECK(!registry.actions.contains("OniTaiji.LeapSmash"));
    CHECK(!registry.actions.contains("OniTaiji.Sweep") && !registry.actions.contains("OniTaiji.OverheadSmash"));
    CHECK(!registry.actions.contains("OniTaiji.Overhead") && !registry.actions.contains("OniTaiji.FuryCombo"));
    CHECK(registry.status.read && registry.status.initialize);
    // 標準操作は B → L2 → 左右の優先順。Momotaro では L2 を技の修飾に使う。
    {
        auto control = ResolveBehavior(resolver, {"Default", "ToyKit.PlayerControl", {}, {}}, player.id);
        rt::ActionController controller;
        controller.actions = registry.actions;
        rt::BehaviorContext ctx{body, {}, controller};
        ctx.allowed = registry.behaviors.at("ToyKit.PlayerControl").requiredActions;
        std::vector<std::string> requests;
        ctx.onResult = [&](const auto& id, auto result, auto) {
            CHECK(result != rt::ActionResult::Unavailable);
            if (id != "ToyKit.Move") requests.push_back(id);
        };
        control->Input(ctx, toy::InputState::FromPressed({Button::B, Button::L2, Button::R1}));
        control->Input(ctx, toy::InputState::FromPressed({Button::L2, Button::R1}));
        control->Input(ctx, toy::InputState::FromPressed({Button::L1}));
        CHECK(requests == (std::vector<std::string>{"ToyKit.ReleaseTarget", "ToyKit.LockTarget", "ToyKit.SelectTarget"}));
        body.ReleaseTarget();
    }
    for (const auto* state : {"Field", "Battle"})
    {
        toy::kit::character::StateDefinition row{state, std::string("OniTaiji.Momotaro.") + state, {}, {}};
        row.implementation = "Lua";
        auto script = ResolveBehavior(resolver, row, player.id);
        CHECK(script->PrepareEnter().empty());
        rt::ActionController controller;
        rt::BehaviorContext ctx{body, {}, controller};
        ctx.owner = state;
        ctx.allowed = registry.behaviors.at(row.behavior).requiredActions;
        using Requests = std::vector<std::pair<std::string, bool>>;
        Requests log;
        for (const auto& id : ctx.Actions())
        {
            controller.actions.emplace(id, rt::ActionSpec{id, id, [&](auto&, const auto& request) {
                log.emplace_back(request.id, request.input != nullptr);
                return true;
            }});
        }
        auto compare = [&](std::initializer_list<Button> keys, std::initializer_list<std::string> actions) {
            const auto input = toy::InputState::FromPressed(keys);
            Requests expected;
            for (const auto& id : actions)
            {
                expected.emplace_back(id, registry.actions.at(id).requiresInput);
            }

            log.clear();
            script->Input(ctx, input);
            CHECK(script->Diagnostic().empty() && log == expected);
        };
        compare({}, {"ToyKit.Move"});
        compare({Button::Y}, {"ToyKit.Move"});
        compare({Button::A, Button::R1}, {"ToyKit.Move", "ToyKit.Jump", "ToyKit.SelectTarget"});
        compare({Button::A, Button::L1, Button::R1}, {"ToyKit.Move", "ToyKit.Jump", "ToyKit.SelectTarget"});
        compare({Button::B}, {"ToyKit.Move", "ToyKit.ReleaseTarget"});
        compare({Button::L2}, {"ToyKit.Move"});
        compare({Button::L1, Button::B}, {"ToyKit.Move", "ToyKit.SelectTarget", "ToyKit.ReleaseTarget"});
        compare({Button::L2, Button::X, Button::B, Button::Y}, {"ToyKit.Move", "OniTaiji.Momotaro.Heal"});
        compare({Button::L2, Button::B, Button::Y}, {"ToyKit.Move", "ToyKit.Melee"});
        compare({Button::L2, Button::L2, Button::B, Button::Y}, {"ToyKit.Move", "ToyKit.Melee"});
        compare({Button::L2, Button::Y}, {"ToyKit.Move", "ToyKit.FireProjectile"});
        compare({Button::L2, Button::Y, Button::Y}, {"ToyKit.Move"});
        compare({Button::L1, Button::L2, Button::B}, {"ToyKit.Move", "ToyKit.SelectTarget", "ToyKit.Melee"});
    }
}

void CheckPlayerDesigner(toy::Application& app, bool draft)
{
    using namespace toy::kit::character;
    using namespace character_designer;
    auto momotaro = ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json");
    // 8 発の周回と散開を検査するため、プレビュー用のコピーだけに弾幕を割り当てる。
    auto fireAction = std::get_if<SkillDesc>(&momotaro.actions.at(1));
    CHECK(fireAction && fireAction->id == "ToyKit.FireProjectile");
    fireAction->projectile = "OrbitVolley";
    Project game{"Game/OniTaiji"};
    BehaviorIndex index;
    index.Refresh(game.Paths(), game.CurrentEvents());
    auto graph = index.Effective(momotaro);
    // 保存済みの Lua と Designer で複製した下書きの両方を試す。
    BehaviorDraft edits;
    auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData(game.game), momotaro);
    auto& registry = resolver.registry;
    for (auto& row : graph.states)
    {
        if (row.id != "Field" && row.id != "Battle")
        {
            continue;
        }
        CHECK(row.behavior == "OniTaiji.Momotaro." + row.id && row.implementation == "Lua");
        if (!draft)
        {
            continue;
        }
        const auto id = edits.Copy(game.Paths(), edits.Name(game.Paths(), momotaro.id + "_" + row.id), resolver, row.behavior);
        CHECK(edits.scripts.at(id).requiredActions == registry.behaviors.at(row.behavior).requiredActions);
        row.behavior = id;
    }
    auto opponent = momotaro;
    opponent.id = "Orc";
    const auto fieldHud = LoadSceneHud(game.Paths(), "Field");
    const auto& markers = fieldHud.lockOnMarkers;
    const auto environment = LoadSceneEnvironment(game.Paths(), "Field");
    CHECK(environment);
    RuntimePreview test(app, game, momotaro, graph, opponent, Vector3(0,0,2), {}, false, &edits,
                        {}, {2.f, 0.f}, {1.f, 0.f}, draft ? HudLayoutDesc{} : fieldHud, environment->Settings().meshRendering);
    tests::CheckCharacterRendering(test.Body(), true, 1.f);
    tests::CheckCharacterRendering(test.TargetBody(), true, 1.f);
    HudBindings markerBindings;
    ActorHud markerHud(markerBindings);
    if (draft)
    {
        markerHud.SetLockOnMarkers(markers, *app.GetAssetManager());
        markerHud.SetLockOnObserver(&test.Body());
    }
    if (!draft)
    {
        CheckPlayerInputRequests(*app.GetAssetManager(), test.Body(), momotaro);
    }
    // 床のないプレビューで飛行中も射手と標的の高さを固定する。
    if (auto* gravity = test.Body().GetActorHandle().Resolve()->GetComponent<toy::GravityComponent>())
        gravity->SetTickEnabled(false);
    const auto& states = test.Machine();
    CHECK(states.Current() == "Field");
    for (int i = 0; i < 3; ++i)
    {
        app.GetActorManager()->Update(.016f, false);
        app.GetPhysWorld()->Step();
    }
    // 初期フレームの描画前なので、候補のスクリーン投影用に正面のカメラを設定する。
    auto* renderer = app.GetRenderer();
    const auto view = renderer->GetViewMatrix(), projection = renderer->GetProjectionMatrix();
    renderer->SetViewMatrix(Matrix4::CreateLookAt(Vector3(0, 3, -6), Vector3(0, 1, 3), Vector3::UnitY));
    renderer->SetProjectionMatrix(Matrix4::CreatePerspectiveFOV(Math::ToRadians(60.f), 1280, 720, .1f, 100.f));
    CHECK(test.Body().HasSensorHit());
    TargetSelector lowest{.policy = TargetPolicy::LowestHp};
    auto* target = dynamic_cast<Character*>(lowest.Select(test.Body()).Resolve());
    CHECK(target && target->GetStatus() && target->GetStatus()->hp == 100);
    if (auto* gravity = target->GetActorHandle().Resolve()->GetComponent<toy::GravityComponent>())
        gravity->SetTickEnabled(false);
    target->SetInt("maxHp", 0);
    CHECK(!target->GetStatus() && lowest.Select(test.Body()).Resolve() == target);
    // HP がない相手は有効だが、最大の int 値を持つ相手よりも後に選ぶ。
    {
        auto other = MakeEnemyCreateInfo(ReadCharacter("Game/OniTaiji/KitGear/Characters/Orc.json"), EnemyTargeting::Fixed);
        other.parameters.SetInt("maxHp", std::numeric_limits<int>::max());
        Character far(&app, other);
        far.BindStatus(registry.status);
        far.SetPosition(Vector3(1, 0, 5));
        for (int i = 0; i < 3; ++i)
        {
            app.GetActorManager()->Update(.016f, false);
            app.GetPhysWorld()->Step();
        }
        CHECK(lowest.Select(test.Body()).Resolve() == &far);
        far.SetInt("hp", 0);
        CHECK(lowest.Select(test.Body()).Resolve() == target);
    }
    test.ProcessInput(toy::InputState::FromPressed({toy::Button::R1}));
    CHECK(test.Body().IsTargetLocked());
    target->SetInt("maxHp", 100);
    target->SetInt("hp", 0);
    CHECK(target->IsDefeated() && !test.Body().IsTargetLocked());
    CHECK(target->GetActorHandle().Resolve()->GetAllComponents<toy::GroundConformSpriteComponent>().empty());
    CHECK(!lowest.Select(test.Body(), target->GetTargetHandle()).Resolve());
    test.Body().ReleaseTarget();
    target->SetInt("hp", 100);
    CHECK(test.Body().TryLockOnTarget());
    auto& markerTerrain = app.GetPhysWorld()->Terrain();
    markerTerrain.SetPolygons({{Vector3(-20,-2,-20), Vector3(0,0,20), Vector3(20,2,-20)}});
    const auto checkMarker = [&](const std::string& file)
    {
        auto& assets = *app.GetAssetManager();
        const auto [mount, path] = assets.SplitPath("Definitions/Textures/UI/" + file);
        const auto texture = assets.GetTexture(mount, path);
        CHECK(texture);
        int count{};
        for (auto* sprite : target->GetActorHandle().Resolve()->GetAllComponents<toy::GroundConformSpriteComponent>())
        {
            if (sprite->IsVisible() && sprite->GetTexture() == texture)
            {
                ++count;
                toy::RenderQueue queue;
                static_cast<toy::FootSpriteComponent*>(sprite)->GatherRenderItems(queue);
                CHECK(queue.Items().size() == 1);
                const auto* mesh = queue.Items().front().geometry.ptr;
                CHECK(mesh->GetVertexCount() == 25);
                const auto* bytes = static_cast<const unsigned char*>(mesh->GetVertexData());
                float first[3], last[3];
                std::memcpy(first, bytes, sizeof(first));
                std::memcpy(last, bytes + 24 * mesh->GetVertexStrideBytes(), sizeof(last));
                CHECK(std::abs(first[1] - .1f * first[0] - .2f) < .001f);
                CHECK(std::abs(std::abs(last[0] - first[0]) - 5.f) < .001f);
                CHECK(std::abs(std::abs(last[2] - first[2]) - 5.f) < .001f);
            }
        }
        CHECK(count == 1);
    };
    checkMarker("lockon.png");
    if (draft)
    {
        const auto noMarkers = [&]
        {
            CHECK(test.Body().IsTargetLocked());
            CHECK(target->GetActorHandle().Resolve()->GetAllComponents<toy::GroundConformSpriteComponent>().empty());
        };
        auto style = markers;
        auto& assets = *app.GetAssetManager();
        style.enabled = false;
        markerHud.SetLockOnMarkers(style, assets);
        noMarkers();
        style.enabled = true;
        style.characters.emplace();
        markerHud.SetLockOnMarkers(style, assets);
        noMarkers();
        style.characters.reset();
        style.candidate.clear();
        markerHud.SetLockOnMarkers(style, assets);
        checkMarker("lockon.png");
        markerHud.SetLockOnMarkers(markers, assets);
        auto* owner = target->GetActorHandle().Resolve();
        const auto before = owner->GetAllComponents<toy::GroundConformSpriteComponent>();
        CHECK(before.size() == 2);
        // 再生成で同じアドレスが再利用されても、部品固有の状態で区別する。
        before.front()->SetGroundLift(.4f);
        markerHud.SetLockOnMarkers(markers, assets);
        CHECK(owner->GetAllComponents<toy::GroundConformSpriteComponent>() == before);
        CHECK(before.front()->GetGroundLift() == .4f);
        style = markers;
        style.groundLift = .3f;
        markerHud.SetLockOnMarkers(style, assets);
        const auto changed = owner->GetAllComponents<toy::GroundConformSpriteComponent>();
        CHECK(changed.size() == 2);
        CHECK(changed.front()->GetGroundLift() == style.groundLift && changed.back()->GetGroundLift() == style.groundLift);
        markerHud.SetLockOnMarkers(markers, assets);
        checkMarker("lockon.png");
        markerHud.SetLockOnMarkersVisible(false);
        noMarkers();
        markerHud.SetLockOnMarkersVisible(true);
        checkMarker("lockon.png");
        markerHud.SetAllVisible(false);
        noMarkers();
        markerHud.SetAllVisible(true);
        markerHud.SetLockOnObserver(nullptr);
        noMarkers();
        {
            ActorHud temporary(markerBindings);
            temporary.SetLockOnMarkers(markers, assets);
            temporary.SetLockOnObserver(&test.Body());
            checkMarker("lockon.png");
        }
        noMarkers();
        markerHud.SetLockOnObserver(&test.Body());
        checkMarker("lockon.png");
    }
    test.Body().ReleaseTarget();
    checkMarker("candidate.png");
    markerTerrain.SetPolygons({});
    CHECK(test.Body().TryLockOnTarget());
    app.GetActorManager()->Update(.016f, false);
    CHECK(app.GetCameraManager()->GetActiveCamera() == test.Body().GetFollowCamera());
    test.Update(.016f);
    CHECK(states.Current() == "Battle");
    // A second sample keeps L2 held while Y is newly pressed.
    const auto fire = toy::InputState::FromPressed({toy::Button::L2, toy::Button::L2, toy::Button::Y});
    CHECK(fire.Down(toy::Button::L2) && !fire.Pressed(toy::Button::L2));
    test.ProcessInput(fire);
    CHECK(test.Body().IsAttacking() && test.Actions().Active().size() == 1);
    auto* actors = app.GetActorManager();
    const auto count = actors->GetCount();
    test.Body().OnAttackActive().Emit({15});
    test.Body().OnAttackActive().Emit({15});
    CHECK(actors->GetCount() == count);
    test.Update(.016f);
    CHECK(actors->GetCount() == count + 8);
    std::vector<toy::ActorHandle> volley;
    for (const auto& handle : actors->ActorsWith<toy::AgentMoveComponent>())
    {
        auto* box = handle.Resolve()->GetComponent<toy::ColliderComponent>();
        if (box && box->HasFlag(toy::C_HITBOX) && box->HasFlag(toy::C_PLAYER_TEAM))
            volley.push_back(handle);
    }
    CHECK(volley.size() == 8);
    const auto launch = volley.front().Resolve()->GetPosition();
    test.Body().OnAttackActive().Emit({15});
    test.Update(.016f);
    CHECK(actors->GetCount() == count + 8);
    DrawPreview([&] { bool top = true; test.Controls(top); });
    test.ProcessInput(toy::InputState::FromPressed({toy::Button::L1, toy::Button::L2, toy::Button::B}));
    CHECK(test.Body().IsTargetLocked() && test.Body().IsAttacking());
    test.Body().StartHitStop(.01f);
    CHECK(test.Body().IsHitStopping());
    test.ProcessInput(toy::InputState::FromPressed({toy::Button::B}));
    CHECK(!test.Body().IsTargetLocked() && test.Body().IsAttacking());
    CHECK(test.lastAction.find(std::string("ToyKit.ReleaseTarget  /  ") + toy::kit::gear::Tr("Started")) != std::string::npos);
    app.GetActorManager()->Update(.016f, false);
    CHECK(app.GetCameraManager()->GetActiveCamera() == test.Body().GetOrbitCamera());
    renderer->SetViewMatrix(view);
    renderer->SetProjectionMatrix(projection);
    test.Update(.016f);
    test.Update(.016f);
    CHECK(states.Current() == "Battle");

    std::vector<Vector3> scattered;
    for (int frame = 0; frame < 235; ++frame)
    {
        app.GetActorManager()->Update(.016f, false);
        test.Update(.016f);
        if (frame == 20 || frame == 60)
        {
            const auto center = test.Body().GetPosition() + Vector3(0, 1.6f, 0);
            int orbiting = 0;
            for (auto& shot : volley)
            {
                CHECK(shot.Resolve());
                if (std::abs((shot.Resolve()->GetPosition() - center).LengthSq() - 4.f) < .001f)
                    ++orbiting;
            }
            if (frame == 20)
            {
                CHECK(orbiting == 8);
                CHECK((volley.front().Resolve()->GetPosition() - launch).LengthSq() > 1.f);
            }
            else CHECK(orbiting > 0 && orbiting < 8);
        }
        if (frame == 80)
        {
            // 攻撃中は再ロックできないので、詠唱終了後に同じ対象を選び直す。
            renderer->SetViewMatrix(Matrix4::CreateLookAt(Vector3(0, 3, -6), Vector3(0, 1, 3), Vector3::UnitY));
            renderer->SetProjectionMatrix(Matrix4::CreatePerspectiveFOV(Math::ToRadians(60.f), 1280, 720, .1f, 100.f));
            CHECK(test.Body().TryLockOnTarget());
            renderer->SetViewMatrix(view);
            renderer->SetProjectionMatrix(projection);
        }
        if (frame == 125)
        {
            for (auto& shot : volley)
            {
                CHECK(shot.Resolve());
                scattered.push_back(shot.Resolve()->GetPosition());
            }
        }
        if (frame == 175)
        {
            CHECK(test.Body().IsTargetLocked());
            const auto aim = test.Body().GetLockedTarget()->GetCenterPosition();
            int closer = 0;
            for (size_t i = 0; i < volley.size(); ++i)
            {
                CHECK(volley[i].Resolve());
                if ((volley[i].Resolve()->GetPosition() - aim).LengthSq() < (scattered[i] - aim).LengthSq())
                    ++closer;
            }
            CHECK(closer > 0);
            test.Body().ReleaseTarget();
        }
    }
    for (auto& shot : volley) CHECK(!shot.Resolve());
    CHECK(states.Current() == "Field" && test.Actions().Active().empty());
    // 自動ロックして踏み込み、振り終えたら元の位置に戻る。
    const auto origin = test.Body().GetPosition();
    test.MoveTarget(origin + test.Body().GetForward() * 5.f);
    for (int i = 0; i < 3; ++i)
    {
        app.GetActorManager()->Update(.016f, false);
        app.GetPhysWorld()->Step();
    }
    const auto slash = toy::InputState::FromPressed({toy::Button::L2, toy::Button::B});
    test.ProcessInput(slash);
    CHECK(test.Body().IsAttacking());
    float peak = 0.f;
    for (int frame = 0; frame < 180 && !test.Actions().Active().empty(); ++frame)
    {
        app.GetActorManager()->Update(.01f, false);
        test.Update(.01f);
        peak = std::max(peak, GetDistanceXZ(test.Body(), origin));
    }
    CHECK(peak > 1.f && peak <= 2.501f);
    CHECK(GetDistanceXZ(test.Body(), origin) < .01f && !test.Body().IsAttackColliderActive());
    CHECK(test.Actions().History().back().id == "ToyKit.Melee");
    CHECK(test.Actions().History().back().status == rt::ActionStatus::Completed);
    test.Update(.016f);
    // 二振り目の振り音と命中音が対になり、命中前には後者を再生しない。
    const auto swingSound = app.GetAssetManager()->GetSoundEffect(toy::Mount::Definitions, "SE/Battle/SwordSwingLight.wav");
    const auto hitSound = app.GetAssetManager()->GetSoundEffect(toy::Mount::Definitions, "SE/Battle/SwordHitLight.wav");
    toy::kit::PlaySE3D(nullptr, toy::Mount::Definitions, "SE/Battle/SwordSwingLight.wav", Vector3{});
    if (std::getenv("TOY_TEST_AUDIO_LIFETIME"))
    {
        const auto refs = swingSound.use_count();
        toy::kit::PlaySE3D(&app, toy::Mount::Definitions, "SE/Battle/SwordSwingLight.wav", origin);
        CHECK(swingSound.use_count() == refs + 1);
    }
    const auto swingRefs = swingSound.use_count();
    const auto hitRefs = hitSound.use_count();
    test.ProcessInput(slash);
    if (std::getenv("TOY_TEST_AUDIO_LIFETIME"))
    {
        CHECK(swingSound && hitSound && swingSound.use_count() == swingRefs + 1 && hitSound.use_count() == hitRefs);
    }
    CHECK(test.Body().IsAttacking() && test.Body().IsTargetLocked());
    CHECK(test.Actions().Active().size() == 1 && test.Actions().Active().begin()->second.run.id == "ToyKit.Melee");
    const auto* motion = test.Body().MotionPlayer();
    CHECK(motion && motion->CurrentClip() == momotaro.ResolveMotions().attack);
    CHECK(motion->GetFlags() == toy::AnimFlags::None);
    CHECK(!test.Body().IsAttackColliderActive());
    for (int frame = 0; frame < 120 && !test.Body().IsAttackColliderActive(); ++frame)
    {
        app.GetActorManager()->Update(.01f, false);
        test.Update(.01f);
    }
    CHECK(test.Body().IsAttackColliderActive());
    CHECK(motion->GetNormalizedTime() >= .52f && motion->GetNormalizedTime() < .75f);
    auto* flash = test.Body().GetActorHandle().Resolve()->GetComponent<toy::PointLightComponent>();
    CHECK(flash && !flash->IsEnabled());
    test.Body().OnAttackHit().Emit({target->GetActorHandle().Resolve(), target->GetPosition(), 10, 90});
    CHECK(flash->IsEnabled() && test.Body().IsHitStopping());
    if (std::getenv("TOY_TEST_AUDIO_LIFETIME"))
    {
        CHECK(hitSound.use_count() == hitRefs + 1);
    }
    test.Body().ReceiveHit({{"damage", 1}});
    test.Update(.016f);
    CHECK(test.Actions().Active().empty());
    CHECK(flash->IsEnabled());
    for (int i = 0; i < 8; ++i) test.Update(.016f);
    CHECK(!flash->IsEnabled());
    // 中断した一撃の購読を次の攻撃に持ち越さない。
    const auto interruptedRefs = hitSound.use_count();
    test.Body().OnAttackHit().Emit({target->GetActorHandle().Resolve(), target->GetPosition(), 10, 80});
    CHECK(hitSound.use_count() == interruptedRefs);
    CHECK(!flash->IsEnabled() && !test.Body().IsAttackColliderActive());
}

// 同じ個体の値を C++ と Lua から更新し、次の索敵前に比率と表示が揃うことを確認する。
void CheckStatusTraits(toy::Application& app)
{
    namespace rt = toy::kit::runtime;
    auto data = character::ReadCharacter("Game/OniTaiji/KitGear/Characters/Orc.json");
    auto hasText = [&](const std::string& text) {
        for (const auto& handle : app.GetActorManager()->ActorsWith<toy::TextBillboardComponent>())
        {
            if (handle.Resolve()->GetComponent<toy::TextBillboardComponent>()->GetText() == text)
            {
                return true;
            }
        }
        return false;
    };
    HudBindings bindings;
    ActorHud hud(bindings);
    ActorHud::Id tracked{};
    data.name = "StatusProbe";
    const auto boards = LoadSceneHud(game_entry::ProjectData("Game/OniTaiji"), "Field").nameBoards;
    hud.SetNameBoards(boards, "Field");
    {
        auto preview = data;
        preview.name = "InitialStatus";
        preview.parameters = {{"maxHp", 100}, {"hp", 30}};
        const game_entry::ProjectData paths("Game/OniTaiji");
        const auto rules = rt::CharacterResolver::ForProject(paths, preview).registry.status;
        character_designer::AppearancePanel panel(app, paths);
        panel.Update(preview, true, rules);
        CHECK(hasText("InitialStatus  HP 100/100"));
        panel.Update(preview, true, {});
        CHECK(hasText("InitialStatus"));
        panel.RemoveActors();
        const auto style = character::MakeEnemyCreateInfo(preview, character::EnemyTargeting::Fixed);
        {
            Character spawning(&app, style);
            int deactivated{};
            auto subscription = spawning.OnDeactivated().Subscribe([&](const LifecycleEvent&)
            {
                ++deactivated;
            });
            spawning.Spawn({.spawnFadeSec = 1.f});
            CHECK(spawning.GetLifecycleState() == LifecycleState::Spawning);
            spawning.Despawn();
            CHECK(deactivated == 1 && spawning.IsDespawned());
        }
        Character body(&app, style);
        tracked = hud.Track(body, style.nameBoard);
        const auto extra = hud.Track(body, style.nameBoard);
        hud.Remove(extra);
        CHECK(hud.IsVisible(tracked) && !hud.IsVisible(extra));
        body.BindStatus(rules);
        CHECK(body.GetInt("hp") == 100 && hasText("InitialStatus  HP 100/100"));
        // 先に HUD を破棄したあと、Actor 回収前に状態が変わっても再表示しない。
        {
            ActorHud transient(bindings);
            auto temporary = style.nameBoard;
            temporary.name = "Temporary";
            transient.SetNameBoards(boards, "Field");
            transient.Track(body, temporary);
            CHECK(hasText("Temporary  HP 100/100"));
        }
        body.SetInt("hp", 80);
        CHECK(hasText("InitialStatus  HP 80/100") && !hasText("Temporary  HP 80/100"));
        body.SetInt("hp", 100);
        // 弾と同じく、名札より後に更新される Actor からダメージを与える。
        struct LateHit final : toy::Actor
        {
            using Actor::Actor;
            TargetHandle target;
            void OnUpdate(float) override
            {
                if (auto* victim = target.Resolve())
                {
                    victim->ReceiveHit({{"damage", 70}});
                }
                DestroyActor();
            }
        };
        app.GetActorManager()->Create<LateHit>()->target = body.GetTargetHandle();
        app.GetActorManager()->Update(.016f, false);
        CHECK(hasText("InitialStatus  HP 30/100"));
        body.SetPosition(Vector3(3, 2, 1));
        hud.Update();
        bool found{};
        for (const auto& handle : app.GetActorManager()->ActorsWith<toy::TextBillboardComponent>())
        {
            auto* name = handle.Resolve()->GetComponent<toy::TextBillboardComponent>();
            if (name->GetText() != "InitialStatus  HP 30/100")
            {
                continue;
            }
            found = true;
            // 移行前後の名札だけを比較する。背景の天候やアニメーションには依存しない。
            toy::RenderQueue queue;
            name->GatherRenderItems(queue);
            const auto texture = name->GetTexture();
            CHECK(texture && name->GetFont()->GetPointSize() == 26);
#if TOY_ENABLE_OPENGL
            if (const auto id = toy::GLTextureGPU::NativeID(*texture))
            {
                GLint previous{};
                glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
                glBindTexture(GL_TEXTURE_2D, id);
                std::vector<unsigned char> pixels(texture->GetWidth() * texture->GetHeight() * 4);
                glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
                glBindTexture(GL_TEXTURE_2D, previous);
                uint64_t checksum{14695981039346656037ULL};
                for (auto value : pixels)
                {
                    checksum = (checksum ^ value) * 1099511628211ULL;
                }
                std::cout << "NameBoard RGBA " << texture->GetWidth() << "x" << texture->GetHeight()
                          << " checksum " << checksum << std::endl;
            }
#endif
            CHECK(handle.Resolve()->GetPosition() == Vector3(3, 2 + style.nameBoard.height, 1));
            // 生存中の再読込で登録、個別非表示、演出中の非表示を失わない。
            auto shared = LoadSceneHud(game_entry::ProjectData("Game/OniTaiji"), "River").nameBoards;
            CHECK(hud.Distance().maxDistance == 30 && hud.Distance().fadeDistance == 5);
            hud.SetNameBoardsVisible(false);
            CHECK(!name->IsVisible());
            hud.SetVisible(tracked, false);
            shared.characters[data.id] = "Name";
            hud.SetNameBoards(shared, "River");
            CHECK(hud.Distance().maxDistance == 0 && !name->IsVisible());
            CHECK(name->GetText() == "InitialStatus");
            hud.SetNameBoardsVisible(true);
            CHECK(!name->IsVisible());
            shared.enabled = false;
            hud.SetNameBoards(shared, "River");
            hud.SetVisible(tracked, true);
            hud.SetNameBoardsVisible(false);
            hud.SetNameBoardsVisible(true);
            CHECK(!name->IsVisible());
            shared.enabled = true;
            hud.SetNameBoards(shared, "River");
            CHECK(name->IsVisible());
            shared.characters[data.id].clear();
            hud.SetNameBoards(shared, "Village");
            CHECK(!name->IsVisible() && !name->GetFont());
            CHECK(hud.Distance().maxDistance == 30);
            hud.SetNameBoards(boards, "Field");
            CHECK(name->IsVisible() && name->GetText() == "InitialStatus  HP 30/100");
            body.SetVisible(false);
            CHECK(!name->IsVisible());
            body.Spawn({.spawnFadeSec = .05f});
            CHECK(!name->IsVisible());
            app.GetActorManager()->Update(.06f, false);
            CHECK(name->IsVisible());
            body.BeginDying();
            CHECK(name->IsVisible());
            body.SetVisible(true);
            CHECK(!name->IsVisible());
        }
        CHECK(found);
    }
    hud.Update();
    CHECK(!hud.IsVisible(tracked) && !hasText("InitialStatus  HP 30/100"));
    // Character 以外でも同じ名札を使い、失効した対象の reader は呼ばない。
    int hp = 12;
    {
        tests::Body tower(app);
        auto style = character::MakeCharacterCreateInfo(data).nameBoard;
        style.name = "Tower";
        tracked = hud.Track(tower, style, [&hp]
        {
            CHECK(hp >= 0);
            return CharacterStatus{hp, 20, false, false};
        }, "Health");
        CHECK(hasText("Tower  HP 12/20"));
        hp = 5;
        hud.Update();
        CHECK(hasText("Tower  HP 5/20"));
    }
    hp = -1;
    app.GetActorManager()->Update(.016f, false);
    hud.Collect();
    CHECK(!hud.IsVisible(tracked) && !hasText("Tower  HP 5/20"));
    data.parameters = {};
    // 作品のステータス読取が setInt 中に例外を投げても、Lua の診断として扱う。
    {
        auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), data);
        auto& registry = resolver.registry;
        registry.status.read = [](const toy::IntParameters& values) -> std::optional<CharacterStatus> {
            if (values.GetInt("throwOnce") == 1)
                throw std::runtime_error("status read failed");
            return std::nullopt;
        };
        auto& spec = registry.behaviors["Test.Throw"];
        spec.script = "Throw.lua";
        spec.draftSource = R"lua(return {onInput=function(self, ctx)
            ctx:setInt("throwOnce", 1)
            ctx:setInt("afterError", 1)
        end})lua";
        rt::StateGraph graph{data.id, "Check", {{"Check", "Test.Throw", {}, {}, "Lua"}}, {}};
        rt::CharacterRuntime actor(&app, ResolveCharacter(resolver, data, &graph), {}, nullptr);
        actor.ProcessInput({});
        auto& body = actor.GetBody();
        // setInt 自体の書き込みは残る。通常の C++ 更新で再度例外を起こさないよう戻す。
        CHECK(body.GetInt("throwOnce") == 1);
        body.SetInt("throwOnce", 0);
        const auto diagnostic = actor.GetBehavior()->Diagnostic();
        CHECK(diagnostic.find("status read failed") != std::string::npos);
        CHECK(diagnostic.find("stack traceback") != std::string::npos);
        CHECK(!body.GetInt("afterError"));
    }
    struct Probe final : rt::Behavior
    {
        void Lifecycle(rt::BehaviorContext& ctx, rt::Phase phase) override
        {
            if (phase != rt::Phase::Enter) return;
            CHECK(!ctx.Trait("healthRatio"));
            ctx.SetInt("maxHp", 40);
            CHECK(ctx.Trait("healthRatio") == 1.f);
            ctx.SetInt("hp", 10);
            CHECK(ctx.Trait("healthRatio") == .25f);
            ctx.SetInt("maxHp", 0);
            CHECK(!ctx.Trait("healthRatio"));
        }
    };
    for (bool lua : {false, true})
    {
        auto resolver = lua ? rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), data)
                            : rt::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(*app.GetAssetManager()), data);
        auto& registry = resolver.registry;
        auto& spec = registry.behaviors["Test.Health"];
        spec.create = [](const auto&) { return std::make_unique<Probe>(); };
        spec.script = "Health.lua";
        spec.draftSource = R"lua(return {onEnter=function(self, ctx)
            assert(ctx:trait("healthRatio") == nil)
            ctx:setInt("maxHp", 40)
            assert(ctx:trait("healthRatio") == 1)
            ctx:setInt("hp", 10)
            assert(ctx:trait("healthRatio") == 0.25)
            ctx:setInt("maxHp", 0)
            assert(ctx:trait("healthRatio") == nil)
        end, onTick=function(self, ctx)
            ctx:trait("healthTypo")
        end})lua";
        rt::StateGraph graph{data.id, "Check", {{"Check", "Test.Health", {}, {}, lua ? "Lua" : "C++"}}, {}};
        rt::CharacterRuntime actor(&app, ResolveCharacter(resolver, data, &graph), {}, nullptr);
        auto& body = actor.GetBody();
        CHECK(actor.GetBehavior()->Diagnostic().empty() && body.GetInt("hp") == 10);
        CHECK(!body.GetStatus() && !body.IsDefeated());
        const auto board = hud.Track(body, character::MakeCharacterCreateInfo(data).nameBoard);
        CHECK(hasText(data.name));
        if (lua)
        {
            actor.Update(.016f);
            CHECK(actor.GetBehavior()->Diagnostic().find("Unknown character trait healthTypo") != std::string::npos);
        }
        body.SetInt("maxHp", 40);
        CHECK(hasText(data.name + "  HP 10/40"));
        body.SetInt("hp", 0);
        CHECK(body.IsDefeated() && hasText(data.name + "  HP 0/40"));
        hud.Remove(board);
    }
}

// 直接 Runtime を呼ばず、シーンに配置した敵と仲間の攻撃中の更新を観測する。
void CheckSceneCombatUpdates(toy::Application& app)
{
    namespace rt = toy::kit::runtime;
    using namespace toy::kit::character;
    struct Scene : IScene
    {
        using IScene::RegisterEnemy;
        using IScene::RegisterCompanion;
        explicit Scene(Character& player) : hero(player) {}
        Character& hero;
        void SpawnCharacters() override { SetCharacterPlayer(hero); }
        void DefineWorld() override
        {
            SceneLayoutDesc layout;
            layout.companions.push_back({.type = "Ninja"});
            layout.spawners.push_back({.type = "Cactoro", .points = {{Vector3::UnitZ}}});
            SetLayout(std::move(layout));
        }
    };
    struct Fighter
    {
        CharacterDesc data;
        rt::CharacterRuntime* actor = nullptr;
        int ticks = 0;

        auto Create(toy::Application* app, Vector3 pos, Prefab* player)
        {
            auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), data);
            auto& registry = resolver.registry;
            registry.binders.push_back([this](auto&, auto*, auto&, const auto&) {
                return rt::CharacterRegistry::Resident{{}, [this](float) { ++ticks; }};
            });
            auto result = std::make_unique<rt::CharacterRuntime>(app, ResolveCharacter(resolver, data), AgentPlacement{pos}, player);
            actor = result.get();
            return result;
        }
    };
    Character player(&app, MakePlayerCreateInfo(ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json")));
    {
        struct SwitchScene : IScene
        {
            using IScene::SetCharacterPlayer;
        } switching;
        switching.Init({&app});
        Character other(&app, MakeNPCCreateInfo(ReadCharacter("Game/OniTaiji/KitGear/Characters/Orc.json")));
        auto count = [&]
        {
            return app.GetActorManager()->ActorsWith<toy::TextBillboardComponent>().size();
        };
        const auto before = count();
        switching.SetCharacterPlayer(player);
        switching.SetCharacterPlayer(other);
        switching.SetCharacterPlayer(player);
        CHECK(count() == before + 1);
        switching.Unload();
        CHECK(count() == before);
    }
    Fighter enemy{ReadCharacter("Game/OniTaiji/KitGear/Characters/Cactoro.json")};
    Fighter ally{ReadCharacter("Game/OniTaiji/KitGear/Characters/Ninja.json")};
    Scene scene(player);
    scene.RegisterEnemy("Cactoro", [&](auto* a, Vector3 pos, Prefab* target) { return enemy.Create(a, pos, target); });
    scene.RegisterCompanion("Ninja", [&](auto* a, Vector3 pos, Prefab& leader) { return ally.Create(a, pos, &leader); });
    scene.Init({&app});
    app.GetActorManager()->Update(.6f, false); // 敵の出現フェードを完了する。
    for (auto* fighter : {&enemy, &ally})
    {
        CHECK(fighter->actor);
        auto& body = fighter->actor->GetBody();
        const auto& motions = fighter->data.ResolveMotions();
        CHECK(body.IsActive() && body.PlayAttack(motions.attack, motions.idle, {0.f, 1.f}));
        CHECK(body.IsAttacking() && !body.IsMovable());
        fighter->ticks = 0;
    }
    scene.Tick(.016f);
    CHECK(enemy.ticks == 1);
    CHECK(ally.ticks == 1);
    scene.Unload();
}

// 戦闘中のキャラクターを進め、攻撃や被弾に伴う状態変化を実際のゲーム環境で確認する。
void CheckFighters(toy::Application& app)
{
    using namespace toy::kit::character;
    using namespace character_designer;
    const auto enemy = ReadCharacter("Game/OniTaiji/KitGear/Characters/Cactoro.json");
    const auto ally = ReadCharacter("Game/OniTaiji/KitGear/Characters/Ninja.json");
    // 役割が変わると、使えなくなった候補をその役割の既定グラフに戻す。
    const toy::kit::StateMachineOption* choice = nullptr;
    DrawPreview([&] { MachinePicker(enemy, choice); });
    CHECK(choice && std::string(choice->name) == "Enemy");
    DrawPreview([&] { MachinePicker(ally, choice); });
    CHECK(std::string(choice->name) == "Companion");
    const auto player = ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json");
    constexpr float dt = 1.f / 60;
    auto sense = [&] {
        for (int i = 0; i < 3; ++i)
        {
            app.GetActorManager()->Update(dt, false);
            app.GetPhysWorld()->Step();
        }
    };
    {
        Project game{"Game/OniTaiji"};
        RuntimePreview test(app, game, enemy, rt::ReadDefinition(game.game / "KitGear/StateGraphs/Cactoro.json"),
                            player, Vector3(0, 0, 6));
        const auto& states = test.Machine();
        CHECK(states.Current() == "Patrol");
        test.MoveTarget(test.Body().GetForward() * 6.f);
        sense();
        test.Update(dt);
        CHECK(states.Current() == "Battle");
        DrawPreview([&] { bool top = true; test.Controls(top); });
        test.Body().SetPosition(Vector3(0, 0, 2));
        test.MoveTarget(Vector3(0, 0, 48));
        test.Update(dt);
        CHECK(states.Current() == "Return");
        for (int i = 0; i < 45; ++i)
        {
            test.Update(dt);
        }
        CHECK(states.Current() == "Patrol");
        const auto time = states.Elapsed();
        test.Body().ReceiveHit({{"damage", 1}});
        test.Update(dt);
        CHECK(states.Elapsed() == time);
        test.Body().ReceiveHit({{"damage", 10000}});
        CHECK(states.Current() == "Dead" && !test.Body().IsAttackColliderActive());
        test.Update(1);
        CHECK(states.Elapsed() == 0);
    }
    app.GetActorManager()->Finalize();
    // 標準グラフを下書きのまま実行し、検知、追跡、攻撃開始を確認する。
    for (const bool patrol : {false, true})
    {
        const auto graph = patrol ? toy::kit::PatrolStateMachine{}.Build(enemy.id)
                                  : toy::kit::EnemyStateMachine{}.Build(enemy.id);
        RuntimePreview test(app, Project{"Game/OniTaiji"}, enemy, graph, player, Vector3(0, 0, 6));
        test.MoveTarget(test.Body().GetForward() * 6.f);
        sense();
        test.Update(dt);
        CHECK(test.Machine().Current() == (patrol ? "Alert" : "Chase"));
        test.MoveTarget(test.Body().GetForward() * 1.5f);
        sense();
        for (int i = 0; i < 90 && !test.Body().IsAttacking(); ++i)
        {
            test.Update(dt);
        }
        CHECK(test.Machine().Current() == "Battle" && test.Body().IsAttacking());
        test.Body().ReceiveHit({{"damage", 10000}});
        CHECK(test.Machine().Current() == "Dead");
    }
    app.GetActorManager()->Finalize();
    {
        auto graph = toy::kit::CompanionStateMachine{}.Build(ally.stateGraph);
        RuntimePreview test(app, Project{"Game/OniTaiji"}, ally, graph, player, Vector3(0, 0, 1));
        test.PlaceEnemy();
        sense();
        test.Update(dt);
        CHECK(test.Machine().Current() == "Battle");
        test.MoveTarget(Vector3(25, 0, 0));
        test.Update(dt);
        CHECK(test.Machine().Current() == "Return");
        test.MoveTarget(Vector3(10, 0, 0));
        test.Update(dt);
        CHECK(test.Machine().Current() == "Return");
        test.MoveTarget(Vector3(2, 0, 0));
        test.Update(dt);
        CHECK(test.Machine().Current() == "Follow");
    }
    app.GetActorManager()->Finalize();
    // 踏み込みがない攻撃でも、直前の移動方向から攻撃対象へ旋回する。
    {
        Character attacker(&app, MakeEnemyCreateInfo(enemy, EnemyTargeting::Fixed));
        Character target(&app, MakePlayerCreateInfo(player));
        target.SetPosition(Vector3::UnitX);
        FaceDirectionXZ(attacker, Vector3::UnitZ);
        CHECK(attacker.PlayAttack(enemy.ResolveMotions().attack, enemy.ResolveMotions().idle, {0.f, 1.f, 0.f, 0.f},
                                  toy::AnimFlags::None, target.GetBodyCollider()));
        app.GetActorManager()->Update(dt, false);
        CHECK(attacker.GetForward().x > 0.f && attacker.GetForward().x < .99f);
        for (int i = 0; i < 8; ++i) app.GetActorManager()->Update(dt, false);
        CHECK(attacker.GetForward().x > .99f && GetDistanceXZ(attacker, Vector3::Zero) < .001f);
    }
    app.GetActorManager()->Finalize();
    for (const std::string id : {"Cactoro", "Dino", "Orc", "Bunny"})
    {
        auto data = ReadCharacter("Game/OniTaiji/KitGear/Characters/" + id + ".json");
        Character target(&app, MakePlayerCreateInfo(player));
        auto create = MakeEnemyFactory(ResolveCharacterTemplate(rt::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(*app.GetAssetManager()), data), data));
        auto agent = create(&app, Vector3::Zero, &target);
        auto* actor = dynamic_cast<rt::CharacterRuntime*>(agent.get());
        CHECK(actor);
        auto& body = actor->GetBody();
        CHECK(body.GetAgentMove() && body.GetTurnSpeedDegPerSec() == 720.f);
        target.SetPosition(body.GetForward() * 1.5f);
        sense();
        actor->Update(dt);
        if (id == "Bunny")
        {
            CHECK(actor->Machine().Current() == "Roam");
            body.ReceiveHit({{"damage", 1}});
        }
        bool struck = false;
        for (int frame = 0; frame < 360; ++frame)
        {
            app.GetActorManager()->Update(dt, false);
            actor->Update(dt);
            CHECK(actor->GetBehavior()->Diagnostic().empty());
            if (body.IsAttackColliderActive())
            {
                struck = true;
                break;
            }
        }
        CHECK(actor->Machine().Current() == "Battle" && struck);
        body.ReceiveHit({{"damage", 10000}});
        CHECK(actor->Machine().Current() == "Dead" && !body.IsAttackColliderActive());
    }
    app.GetActorManager()->Finalize();
    {
        Project game{"Game/OniTaiji"};
        auto graph = rt::ReadDefinition(game.game / "KitGear/StateGraphs/Ninja.json");
        graph.states.front().parameters = {{"followSpeed", 6}, {"followDistance", 4}, {"stopDistance", 2}, {"returnDistance", 8}, {"maxLeaderDistance", 12}};
        graph.states.at(1).parameters["attackRange"] = 3.75f;
        {
            RuntimePreview trial(app, game, ally, graph, player, Vector3(0, 0, 1), "ToyKit.Chase");
            CHECK(trial.AttackRange() == 3.75f);
        }
        RuntimePreview test(app, game, ally, graph, player, Vector3(0, 0, 1));
        const auto& states = test.Machine();
        CHECK(states.Current() == "Follow");
        test.PlaceEnemy();
        sense();
        test.Update(dt);
        test.Update(dt);
        CHECK(states.Current() == "Battle" && states.Depth() == 1);
        CHECK(test.AttackRange() == 3.75f);
        test.MoveTarget(Vector3(15, 0, 0));
        test.Update(dt);
        test.Update(dt);
        CHECK(states.Current() == "Follow");
        const auto before = test.Body().GetPosition();
        test.Update(dt);
        CHECK(std::abs(GetDistanceXZ(test.Body(), before) - 6.f * dt) < .001f);
        test.MoveTarget(Vector3(10, 0, 0));
        test.PlaceEnemy();
        sense();
        test.Update(dt);
        CHECK(states.Current() == "Follow"); // Still outside the regroup radius.
        test.MoveTarget(Vector3(0, 0, 6));
        test.PlaceEnemy();
        sense();
        test.Update(dt);
        test.Update(dt);
        CHECK(states.Current() == "Battle");
        test.RemoveEnemy();
        sense();
        test.Update(dt);
        test.Update(dt);
        CHECK(states.Current() == "Follow");
        test.SetTargetPresent(false);
        const auto stopped = test.Body().GetPosition();
        test.PlaceEnemy();
        sense();
        test.Update(dt);
        CHECK(states.Current() == "Follow" && GetDistanceXZ(test.Body(), stopped) < .001f);
        test.SetTargetPresent(true);
        sense();
        for (int frame = 0; frame < 360 && !test.Body().IsAttackColliderActive(); ++frame)
        {
            app.GetActorManager()->Update(dt, false);
            test.Update(dt);
        }
        CHECK(states.Current() == "Battle" && test.Body().IsAttackColliderActive());
        test.Body().ReceiveHit({{"damage", 10000}});
        CHECK(states.Current() == "Dead" && !test.Body().IsAttackColliderActive());
    }
    app.GetActorManager()->Finalize();

    for (const auto* language : {"Lua", "C++"})
    {
        Project game{"Game/OniTaiji"};
        auto graph = rt::ReadDefinition(game.game / "KitGear/StateGraphs/Ninja.json");
        graph.states.front().implementation = language;
        graph.states.front().behavior = "ToyKit.Preset.FollowLeader";
        graph.states.front().parameters = {{"followDistance", 3}, {"stopDistance", 1}};
        RuntimePreview test(app, game, ally, graph, player, Vector3(3, 0, 0));
        test.Update(dt);
        CHECK(GetDistanceXZ(test.Body(), Vector3::Zero) < .001f);
        CHECK(test.Body().GetAgentMove() && test.Body().GetTurnSpeedDegPerSec() == 720.f);
        test.MoveTarget(Vector3(3.5f, 0, 0));
        for (int i = 0; i < 60; ++i)
        {
            test.Update(dt);
            app.GetActorManager()->Update(dt, false);
            if (i == 0)
            {
                CHECK(test.Body().GetForward().x > 0.f && test.Body().GetForward().x < .99f);
            }
        }
        CHECK(test.Body().GetForward().x > .99f);
        CHECK(std::abs(test.Body().GetPosition().x - 2.5f) < .001f);
        test.SetTargetPresent(false);
        test.Update(dt);
        CHECK(test.lastAction.find("ToyKit.Idle") != std::string::npos);
    }
    app.GetActorManager()->Finalize();
    using Fighter = TypedAgent<Character>;
    SpawnGroup<Fighter> group;
    rt::CharacterRuntime* live = nullptr;
    int count = 0;
    auto& assets = *app.GetAssetManager();
    auto createEnemy = MakeEnemyFactory(ResolveCharacterTemplate(rt::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), enemy), enemy));
    // 生成と再出現ではグラフと行動宣言を再読込しない。モデルのマウントは維持する。
    const auto original = *assets.FindMount(DefinitionPaths::Root);
    auto isolated = original.directories;
    isolated[DefinitionPaths::StateGraphs] = "Unavailable/Graphs";
    isolated[DefinitionPaths::BehaviorScripts] = "Unavailable/Behaviors";
    assets.Mount(DefinitionPaths::Root, original.root, isolated);
    Spawner<Fighter> spawner(.1f, [&](const Vector3& position) {
        auto agent = createEnemy(&app, position, nullptr);
        live = dynamic_cast<rt::CharacterRuntime*>(agent.get());
        ++count;
        return agent;
    });
    spawner.AddPoint({.position = Vector3(3, 0, 2)});
    spawner.Update(dt, group);
    CHECK(count == 1 && live);
    group.Update(dt);
    CHECK(live->Machine().Elapsed() == dt);
    live->GetBody().ReceiveHit({{"damage", 10000}});
    CHECK(live->Machine().Current() == "Dead");
    live->GetBody().Despawn();
    spawner.Update(.2f, group);
    CHECK(count == 2);
    group.Update(dt);
    CHECK(live->Machine().Current() == "Patrol" && live->Machine().Elapsed() == dt);
    CHECK(live->Reason() == "Initial");
    group.StopAll();
    assets.Mount(DefinitionPaths::Root, original.root, original.directories);
}

// 同じ敵と標的で、標準 Lua の攻撃前後の違いを確認する。
void CheckCombatPresets(toy::Application& app)
{
    using namespace toy::kit::character;
    namespace rt = toy::kit::runtime;
    const auto enemy = ReadCharacter("Game/OniTaiji/KitGear/Characters/Orc.json");
    Character target(&app, MakePlayerCreateInfo(ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json")));
    auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), enemy);
    auto& registry = resolver.registry;
    int residentTicks = 0;
    registry.binders.push_back([&](auto&, auto*, auto&, const auto&) {
        return rt::CharacterRegistry::Resident{{}, [&](float) { ++residentTicks; }};
    });
    std::string last;
    registry.onResult = [&](const auto& id, auto result, auto) {
        if (result == rt::ActionResult::Started) last = id;
    };
    constexpr float dt = 1.f / 60;
    for (const auto* language : {"Lua", "C++"})
    {
        // 両実装とも同じスロットから個体固有の技を開始し、元の技は装備しない。
        auto mapped = resolver;
        mapped.registry.RegisterBinding("Test.Strike", "Melee");
        rt::StateGraph melee{enemy.stateGraph, "Trial", {{"Trial", "ToyKit.Preset.AggressiveMelee", {}, {}, language}}, {}};
        melee.states.front().actionBindings["attack"] = "Test.Strike";
        {
            rt::CharacterRuntime fighter(&app, ResolveCharacter(mapped, enemy, &melee), {}, &target);
            target.SetPosition(fighter.GetBody().GetPosition() + fighter.GetBody().GetForward() * 1.5f);
            last.clear();
            fighter.Update(dt);
            CHECK(last == "Test.Strike");
            CHECK(!fighter.Actions().actions.contains("ToyKit.Melee"));
        }
        rt::StateGraph graph{enemy.stateGraph, "Trial", {{"Trial", "ToyKit.Preset.ReturnHome", {}, {}, language}}, {}};
        rt::CharacterRuntime returning(&app, ResolveCharacter(resolver, enemy, &graph), {}, &target);
        returning.GetBody().SetPosition(Vector3(3, 0, 0));
        last.clear();
        returning.Update(.1f);
        CHECK(last == "ToyKit.ReturnHome" && returning.GetBody().GetPosition().x < 3.f);
        // 同じ帰還処理で、通知の有無と次の更新での遷移を確認する。
        for (const bool notify : {false, true})
        {
            auto arrival = graph;
            arrival.states.push_back({"Done", "ToyKit.Inactive", {}, {}});
            arrival.transitions.push_back({"Trial", "Done", "Test.Arrived", rt::Operation::Change, rt::TransitionTrigger::Event});
            if (notify)
            {
                arrival.states.front().signalBindings["arrived"] = "Test.Arrived";
            }
            auto bus = std::make_shared<toy::kit::EventBus>();
            bus->Registry().Register({"Test.Arrived", {}, toy::kit::EventScope::Self});
            rt::CharacterRuntime sample(&app, ResolveCharacter(resolver, enemy, &arrival), {}, &target);
            sample.AttachEventBus(bus);
            sample.Update(dt);
            CHECK(sample.Machine().Current() == "Trial");
            bus->Dispatch();
            sample.Update(dt);
            CHECK(sample.Machine().Current() == (notify ? "Done" : "Trial"));
        }
    }
    for (const auto* language : {"Lua", "C++"})
    for (const std::string name : {"AdaptiveMelee", "AggressiveMelee", "DefensiveMelee", "HitAndRun",
                                   "MultiMelee", "StrafeAndAttack", "Coward", "Berserker"})
    {
        rt::StateGraph graph{enemy.stateGraph, "Trial", {{"Trial", "ToyKit.Preset." + name, {}, {}, language}}, {}};
        if (name == "AdaptiveMelee")
        {
            graph.states.front().parameters = {{"retreatChance", 1}, {"lowHpRetreatChance", 1}, {"retreatSec", .5f}};
        }
        rt::CharacterRuntime npc(&app, ResolveCharacter(resolver, enemy, &graph), {}, &target);
        auto& body = npc.GetBody();
        auto step = [&] {
            last.clear();
            app.GetActorManager()->Update(dt, false);
            npc.Update(dt);
            CHECK(npc.GetBehavior()->Diagnostic().empty());
        };
        target.SetPosition(Vector3(0, 0, 8));
        step();
        CHECK(last == (name == "DefensiveMelee" ? "ToyKit.Observe" : "ToyKit.Chase"));
        target.SetPosition(body.GetPosition() + body.GetForward() * 1.5f);
        if (name == "Coward")
        {
            body.SetInt("hp", 1);
            step();
            CHECK(last == "ToyKit.Flee");
            body.SetInt("hp", body.GetStatus()->maxHp);
        }
        step();
        if (name == "StrafeAndAttack") CHECK(last == "ToyKit.Strafe");
        if (name == "DefensiveMelee") CHECK(last == "ToyKit.Observe");
        for (int frame = 0; frame < 120 && !body.IsAttacking(); ++frame) step();
        CHECK(body.IsAttacking() && npc.Actions().Active().size() == 1);
        // 攻撃中に判断を止めても、実行中の Action は発動フレームを処理する。
        const int ticks = residentTicks;
        const float elapsed = npc.Actions().Active().begin()->second.run.elapsed;
        CHECK(!body.IsMovable() || body.IsPlayingAnimationOnce());
        npc.Update(dt);
        CHECK(npc.Actions().Active().size() == 1);
        CHECK(npc.Actions().Active().begin()->second.run.elapsed > elapsed);
        CHECK(residentTicks == ticks + 1);
        for (int frame = 0; frame < 240 && !npc.Actions().Active().empty(); ++frame) step();
        CHECK(npc.Actions().Active().empty());
        if (name == "HitAndRun" || name == "AdaptiveMelee")
        {
            step();
            CHECK(last == "ToyKit.Retreat");
            for (int frame = 0; frame < 90 && last != "ToyKit.Observe"; ++frame) step();
            CHECK(last == "ToyKit.Observe");
        }
        if (name == "Berserker")
        {
            body.SetInt("hp", 1);
            for (int frame = 0; frame < 24 && !body.IsAttacking(); ++frame) step();
            CHECK(body.IsAttacking()); // 通常の1秒より短い間隔で再攻撃する。
        }
    }
    for (const auto* language : {"Lua", "C++"})
    {
        // 至近距離では待機し、近くで視認したら逃走し、見失ったら帰還する。
        const auto rabbit = ReadCharacter("Game/OniTaiji/KitGear/Characters/Bunny.json");
        auto probe = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), rabbit);
        probe.registry.onResult = registry.onResult;
        rt::StateGraph graph{rabbit.stateGraph, "Roam", {{"Roam", "ToyKit.Preset.WanderAndFlee", {}, {}, language}}, {}};
        rt::CharacterRuntime sample(&app, ResolveCharacter(probe, rabbit, &graph), {}, &target);
        target.SetPosition(sample.GetBody().GetForward() * 2.f);
        last.clear();
        sample.Update(dt);
        CHECK(last == "ToyKit.Idle");
        target.SetPosition(sample.GetBody().GetForward() * 6.f);
        for (int i = 0; i < 3; ++i)
        {
            app.GetActorManager()->Update(dt, false);
            app.GetPhysWorld()->Step();
        }
        sample.Update(dt);
        CHECK(last == "ToyKit.Flee");
        sample.SetTarget(nullptr);
        sample.Update(dt);
        CHECK(last == "ToyKit.ReturnHome");
    }
}

// NPC をシーンに配置し、登録した振る舞いとアクションが実際の更新で連携することを確かめる。
void CheckRuntimeNPC(toy::Application& app)
{
    using namespace toy::kit::character;
    namespace rt = toy::kit::runtime;
    const auto load = [](std::string name) {
        return ReadCharacter("Game/OniTaiji/KitGear/Characters/" + name + ".json");
    };
    for (const auto* id : {"Momotaro", "Master"})
    {
        toy::kit::TargetHandle handle;
        {
            const Vector3 pos(1, 0, 3);
            toy::kit::CastActor cast(&app, MakeNPCCreateInfo(load(id)), pos);
            handle = cast.GetBody().GetTargetHandle();
            cast.Update(.016f);
            CHECK(!cast.GetBehavior() && handle.Resolve() == &cast.GetBody());
            CHECK((cast.GetBody().GetPosition() - pos).Length() < .001f);
        }
        CHECK(!handle.Resolve());
    }
    Character player(&app, MakePlayerCreateInfo(load("Momotaro")));
    auto noriko = ParseCharacter(CharacterJson(load("Noriko")));
    CHECK(noriko.UsesAgentMovement() && noriko.turnSpeedDegPerSec == 720.f);
    auto roam = rt::ReadDefinition("Game/OniTaiji/KitGear/StateGraphs/Noriko.json").states.front();
    CHECK(roam.parameters.at("moveSpeed") == 4 && roam.parameters.at("stopRange") == 0);
    for (const auto* language : {"Lua", "C++"})
    {
        auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), noriko);
        rt::StateGraph graph{noriko.stateGraph, "Trial", {{"Trial", "ToyKit.Preset.IdleVariation", {}, {}, language}}, {}};
        auto& state = graph.states.front();
        state.parameters = {{"waitMin", 0}, {"waitMax", 0}, {"randomFirst", 0}};
        state.actionBindings = {{"variationA", "OniTaiji.RestSit"}, {"variationC", "OniTaiji.RestStretch"}};
        rt::CharacterRuntime sample(&app, ResolveCharacter(resolver, noriko, &graph), {}, nullptr);
        sample.Update(.05f);
        CHECK(sample.GetBehavior()->Diagnostic().empty());
        CHECK(sample.GetBody().MotionPlayer()->CurrentClip() == 4);
    }
    // 同じキーの割り当てを変えるだけで両言語が違うクリップを再生する。
    {
        auto mapped = noriko;
        mapped.motions.custom.at("punch") = 4;
        mapped.actions.emplace_back(PlayMotionDesc{"Test.Fixed", "punch", "固定", MotionPlayback{0.f, 0.f, true}});
        rt::CharacterRegistry registry;
        registry.Standard(mapped);
        Character cat(&app, MakeNPCCreateInfo(mapped));
        cat.PlayAnimation(mapped.ResolveMotions().idle);
        rt::ActionController controller;
        const std::string id = "Test.Play";
        registry.RegisterBinding(id, "PlayMotion");
        controller.actions.emplace(id, registry.actions.at(id));
        rt::BehaviorContext ctx{cat, {}, controller};
        ctx.allowed = {id};
        ctx.owner = "Trial";
        const auto* player = cat.MotionPlayer();
        CHECK(player);
        CHECK(ctx.Request(id, rt::MotionRequest{"CAT_PUNCH"}).result == rt::ActionResult::Rejected);
        CHECK(ctx.Request(id, rt::MotionRequest{"punch", -1}).result == rt::ActionResult::Rejected);
        CHECK(controller.Active().empty() && player->CurrentClip() == 0);
        const auto once = ctx.Request(id, rt::MotionRequest{"punch"});
        CHECK(once.handle && player->CurrentClip() == 4 && player->IsPlayingOnce());
        CHECK(ctx.Request(id, rt::MotionRequest{"stretch"}).result == rt::ActionResult::Rejected);
        for (int i = 0; i < 200 && !controller.Active().empty(); ++i)
        {
            app.GetActorManager()->Update(.05f, false);
            controller.Update(cat, .05f);
        }
        CHECK(ctx.Status(once.handle).status == rt::ActionStatus::Completed && player->CurrentClip() == 0);
        CHECK(ctx.Status(once.handle).reason == "Completed");
        auto script = rt::MakeLuaStateBehavior({}, "Motion", std::make_shared<const std::string>(R"lua(
            return {onEnter=function(self,ctx)
                assert(ctx:request("Test.Play", {name="CAT_PUNCH"}) == "Rejected")
                local result, handle = ctx:request("Test.Play", {name="punch", loop=true, blendIn=0, blendOut=0.1})
                assert(result == "Started" and handle)
                self.handle = handle
            end, onExit=function(self,ctx)
                assert(ctx:cancel(self.handle))
                assert(ctx:status(self.handle) == "Cancelled")
            end}
        )lua"));
        CHECK(script->PrepareEnter().empty());
        script->Lifecycle(ctx, rt::Phase::Enter);
        CHECK(script->Diagnostic().empty() && player->IsLooping() && player->CurrentClip() == 4);
        controller.Update(cat, 20);
        CHECK(controller.Active().size() == 1);
        script->Lifecycle(ctx, rt::Phase::Exit);
        CHECK(script->Diagnostic().empty() && player->CurrentClip() == 0 && controller.Active().empty());
        const auto loop = ctx.Request(id, rt::MotionRequest{.name = "wander", .loop = true});
        CHECK(loop.handle && player->CurrentClip() == 1);
        controller.Leave(cat, ctx.owner, false, "Exit");
        CHECK(ctx.Status(loop.handle).status == rt::ActionStatus::Cancelled && player->CurrentClip() == 0);
        controller.actions.emplace("Test.Fixed", registry.actions.at("Test.Fixed"));
        ctx.allowed = {"Test.Fixed"};
        CHECK(ctx.Request("Test.Fixed", rt::MotionRequest{"wander"}).result == rt::ActionResult::Rejected);
        const auto fixed = ctx.Request("Test.Fixed");
        CHECK(fixed.handle && player->CurrentClip() == 4 && player->IsLooping());
        controller.Leave(cat, ctx.owner, false, "Exit");
        CHECK(ctx.Status(fixed.handle).status == rt::ActionStatus::Cancelled && player->CurrentClip() == 0);
    }
    auto createNPC = MakeNPCFactory(ResolveCharacterTemplate(rt::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(*app.GetAssetManager()), noriko), noriko));
    auto npc = createNPC(&app, Vector3::Zero, &player);
    auto* actor = dynamic_cast<rt::CharacterRuntime*>(npc.get());
    CHECK(actor && actor->Machine().Current() == "Roam");
    auto& body = actor->GetBody();
    CHECK(!player.GetActorHandle().Resolve()->GetComponent<toy::AgentMoveComponent>());
    CHECK(body.GetActorHandle().Resolve()->GetAllComponents<toy::AgentMoveComponent>().size() == 1);
    CHECK(body.GetAgentMove() && body.GetTurnSpeedDegPerSec() == 720.f);
    const auto initial = body.GetForward();
    player.SetPosition(initial * 3.f);
    for (int i = 0; i < 3; ++i)
    {
        app.GetActorManager()->Update(.016f, false);
        app.GetPhysWorld()->Step();
    }
    CHECK(body.CanSee(player));
    const auto before = GetDistanceXZ(body, player.GetPosition());
    actor->Update(.1f);
    app.GetActorManager()->Update(.1f, false);
    CHECK(actor->GetBehavior()->Diagnostic().empty());
    CHECK(std::abs(GetDistanceXZ(body, player.GetPosition()) - before) < .001f);
    // 海苔子に追いつくと一度だけ威嚇し、再生終了まで移動せずに逃走を再開する。
    auto* skin = body.GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
    CHECK(skin && skin->Animation());
    auto* animation = skin->Animation();
    CHECK(animation->CurrentClip() == 0);
    auto tick = [&] {
        actor->Update(.05f);
        app.GetActorManager()->Update(.05f, false);
        CHECK(actor->GetBehavior()->Diagnostic().empty());
    };
    // モデルは yaw が180度なので、Root の -Z が見た目の正面。
    auto facing = [&] {
        Matrix4 root;
        CHECK(skin->BoneWorld("Root", root));
        return -Vector3::Dot(root.GetZAxis(), body.GetForward());
    };
    CHECK(facing() > .99f);
    CHECK(std::abs(Vector3::Dot(initial, body.GetForward())) < .95f);
    for (int i = 0; i < 5; ++i) tick();
    CHECK(facing() > .99f && Vector3::Dot(initial, body.GetForward()) < -.99f);
    CHECK(animation->CurrentClip() == 2 && GetDistanceXZ(body, player.GetPosition()) > before);
    player.SetPosition(body.GetPosition() - body.GetForward() * 2.f);
    const auto start = body.GetPosition();
    tick();
    CHECK(animation->CurrentClip() == 3 && body.IsPlayingAnimationOnce());
    CHECK(facing() > .99f);
    CHECK(std::abs(Vector3::Dot(initial, body.GetForward())) < .95f);
    for (int i = 0; i < 5; ++i) tick();
    CHECK(facing() > .99f && Vector3::Dot(initial, body.GetForward()) > .99f);
    for (int i = 0; i < 13; ++i) tick();
    CHECK(GetDistanceXZ(body, start) < .001f && !body.IsAttackColliderActive());
    for (int i = 0; i < 10 && GetDistanceXZ(body, start) < .001f; ++i) tick();
    CHECK(animation->CurrentClip() == 2 && GetDistanceXZ(body, start) > 0);
    CHECK(Vector3::Dot(initial, body.GetForward()) < -.5f);
    // 最初の休憩の終了後は別の動作を選び、途中でも次の接近に反応する。
    player.SetPosition(body.GetPosition() + Vector3(30, 0, 0));
    for (int i = 0; i < 210 && !body.IsPlayingAnimationOnce(); ++i) tick();
    const auto rest = animation->CurrentClip();
    CHECK(rest == 4 || rest == 5);
    for (int i = 0; i < 100 && body.IsPlayingAnimationOnce(); ++i) tick();
    CHECK(animation->CurrentClip() == 0);
    for (int i = 0; i < 210 && !body.IsPlayingAnimationOnce(); ++i) tick();
    CHECK(animation->CurrentClip() == (rest == 4 ? 5 : 4));
    player.SetPosition(body.GetPosition() + body.GetForward() * 2.f);
    tick();
    CHECK(animation->CurrentClip() == 3 && actor->Actions().Active().size() == 1);
    // 会話開始時の一度の FaceTarget だけで停止したまま相手を向き切る。
    for (int i = 0; i < 30; ++i) tick();
    const auto talkStart = body.GetPosition();
    const auto toward = body.GetForward() * -1.f;
    player.SetPosition(talkStart + toward * 3.f);
    actor->SetDialogue(true);
    CHECK(actor->Machine().Current() == "Dialogue");
    tick();
    CHECK(std::abs(Vector3::Dot(toward, body.GetForward())) < .95f);
    for (int i = 0; i < 5; ++i) tick();
    CHECK(Vector3::Dot(toward, body.GetForward()) > .99f);
    CHECK(GetDistanceXZ(body, talkStart) < .001f);
    actor->SetDialogue(false);
    CHECK(actor->Machine().Current() == "Roam");
    // 実センサーで発見後、視界外でも距離・経過時間で行動を切り替える。
    for (const auto* language : {"Lua", "C++"})
    for (const std::string name : {"Chase", "Guard", "TimedFlee", "ThreatenAndFlee"})
    {
        auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), noriko);
        auto& registry = resolver.registry;
        std::string last;
        registry.onResult = [&](const auto& id, auto result, auto) {
            if (result == rt::ActionResult::Started) last = id;
        };
        rt::StateGraph graph{noriko.stateGraph, "Trial", {{"Trial", "ToyKit.Preset." + name, {}, {}, language}}, {}};
        const bool threaten = name == "ThreatenAndFlee";
        if (threaten)
        {
            graph.states.front().actionBindings = roam.actionBindings;
        }
        if (name == "TimedFlee" || threaten)
        {
            graph.states.front().parameters = {{"fleeDurationMin", .25f}, {"fleeDurationMax", .25f},
                {"observeDurationMin", .25f}, {"observeDurationMax", .25f}, {"stopRange", 0}};
        }
        rt::CharacterRuntime trial(&app, ResolveCharacter(resolver, noriko, &graph), {}, &player);
        auto& cat = trial.GetBody();
        player.SetPosition(cat.GetForward() * 5.f);
        for (int i = 0; i < 3; ++i)
        {
            app.GetActorManager()->Update(.016f, false);
            app.GetPhysWorld()->Step();
        }
        CHECK(cat.CanSee(player));
        auto step = [&](float dt, const char* action) {
            last.clear();
            trial.Update(dt);
            CHECK(trial.GetBehavior()->Diagnostic().empty() && last == action);
        };
        if (name == "TimedFlee" || threaten)
        {
            step(.25f, "ToyKit.Flee");
            step(.25f, "ToyKit.FaceTarget");
            step(.25f, "ToyKit.Flee");
            if (threaten)
            {
                player.SetPosition(cat.GetPosition() + Vector3(0, 0, 2));
                step(.05f, "OniTaiji.Threaten");
                CHECK(cat.IsPlayingAnimationOnce() && !cat.IsAttackColliderActive());
                for (int i = 0; i < 40 && cat.IsPlayingAnimationOnce(); ++i)
                {
                    app.GetActorManager()->Update(.05f, false);
                    trial.Update(.05f);
                }
                step(.05f, "ToyKit.Flee");
                player.SetPosition(cat.GetPosition() + Vector3(0, 0, 3.5f));
                step(.05f, "ToyKit.Flee");
                player.SetPosition(cat.GetPosition() + Vector3(0, 0, 2));
                step(.05f, "OniTaiji.Threaten");
            }
        }
        else
        {
            if (name == "Guard") step(1.f, "ToyKit.FaceTarget");
            step(.1f, "ToyKit.RunToTarget");
            CHECK(GetDistanceXZ(cat, player.GetPosition()) < 5);
        }
        if (threaten)
        {
            continue;
        }
        trial.SetTarget(nullptr);
        step(.1f, name == "Guard" ? "ToyKit.WalkToOffset" : "ToyKit.Idle");
    }
    auto master = load("Master");
    for (bool blocked : {false, true})
    {
        rt::StateGraph graph{master.stateGraph, "Exit", {{"Exit", "ToyKit.ExitStage", {},
            {{"distance", 1.f}, {"speed", 4.f}, {"fadeSec", 0.f}, {"timeoutSec", .5f}}}}, {}};
        rt::CharacterRuntime npc(&app, ResolveCharacter(rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), master), master, &graph), {}, nullptr);
        auto& body = npc.GetBody();
        body.SetPosition(Vector3(2,0,0));
        body.SetStageCenter(Vector3(4,0,0));
        npc.Update(.01f);
        CHECK(body.IsExiting());
        if (blocked) body.SetMovable(false);
        npc.Update(.125f);
        CHECK(std::abs(body.GetPosition().x - (blocked ? 2.f : 1.5f)) < .05f);
        npc.Update(.125f);
        if (blocked)
        {
            CHECK(body.IsExiting());
            npc.Update(.25f);
        }
        CHECK(body.IsDespawned() && !body.IsDefeated());
    }
    {
        character_designer::Project game{"Game/OniTaiji"};
        rt::StateGraph draft{master.stateGraph, "Trial", {{"Trial", "ToyKit.Preset.Patrol", {}, {}, "Lua"}}, {}};
        character_designer::RuntimePreview preview(app, game, master, draft, load("Momotaro"), Vector3(8,0,0));
        preview.Update(.1f);
        CHECK(preview.Body().GetPosition().x < 0);
        CHECK(preview.Body().GetAgentMove() && preview.Body().GetTurnSpeedDegPerSec() == 720.f);
        // 別の NPC にも設定だけで適用でき、プレビューが保存済みの角速度を使う。
        {
            auto configured = master;
            configured.turnSpeedDegPerSec = 90.f;
            character_designer::RuntimePreview sample(app, game, ParseCharacter(CharacterJson(configured)),
                                                       draft, load("Momotaro"), Vector3(8,0,0));
            auto& previewBody = sample.Body();
            CHECK(previewBody.GetAgentMove() && previewBody.GetTurnSpeedDegPerSec() == 90.f);
            previewBody.SetRotation(Quaternion::Identity);
            FaceDirectionXZ(previewBody, Vector3::UnitX);
            app.GetActorManager()->Update(.5f, false);
            CHECK(std::abs(previewBody.GetForward().x - .707107f) < .001f);
        }
        auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData(game.game), master);
        auto& registry = resolver.registry;
        std::string last;
        registry.onResult = [&](const auto& id, auto, auto) { last = id; };
        {
            // Lua の発行順よりグラフ順を優先し、未採用の通知は次の状態に持ち越さない。
            auto bus = std::make_shared<EventBus>();
            EventBus other;
            int delivered = 0;
            for (auto* b : {bus.get(), &other})
            {
                b->Registry().Register({"Test.Done", {}, EventScope::Self});
                b->Registry().Register({"Test.Other", {}, EventScope::Self});
            }
            auto otherSlot = other.ConnectSlot("Test.Done", [](const auto&) { CHECK(false); });
            auto sceneSlot = bus->ConnectSlot("Test.Done", [&](const Event& event) {
                CHECK(event.source.definitionId == master.id && event.source.state == "Trial");
                if (++delivered == 1)
                {
                    bus->EmitSignal(event);
                }
            });
            auto events = draft;
            events.states.push_back({"Next", "ToyKit.Inactive", {}, {}, "C++"});
            events.states.push_back({"Wrong", "ToyKit.Inactive", {}, {}, "C++"});
            events.transitions = {{"Trial", "Next", "Test.Done", rt::Operation::Change, rt::TransitionTrigger::Event}, {"Trial", "Wrong", "Test.Other", rt::Operation::Change, rt::TransitionTrigger::Event},
                                  {"Next", "Wrong", "Test.Other", rt::Operation::Change, rt::TransitionTrigger::Event}};
            auto probe = resolver;
            probe.registry.behaviors.at("ToyKit.Preset.Patrol").draftSource =
                "return {onTick=function(self,ctx) ctx:emitSignal('Test.Other'); ctx:emitSignal('Test.Done'); ctx:emitSignal('Test.Done') end}";
            rt::CharacterRuntime signal(&app, ResolveCharacter(probe, master, &events), {}, &player);
            signal.AttachEventBus(bus);
            signal.Update(.1f);
            CHECK(signal.Machine().Current() == "Trial");
            bus->Dispatch();
            signal.Update(.1f);
            CHECK(signal.Machine().Current() == "Next" && signal.Reason() == "Test.Done");
            signal.Update(.1f);
            CHECK(signal.Machine().Current() == "Next");

            bus->Dispatch();
            CHECK(delivered == 0); // Self は Scene に漏れない。
            struct Notify : rt::Behavior
            {
                void Tick(rt::BehaviorContext& ctx, float) override
                {
                    ctx.EmitSignal({.event="Test.Done", .scope=EventScope::Scene});
                    ctx.EmitSignal({.event="Test.Done", .scope=EventScope::Scene});
                }
            };
            auto native = events;
            native.states.front().implementation = "C++";
            native.states.front().behavior = "Test.Notify";
            probe.registry.behaviors["Test.Notify"].create = [](const auto&) { return std::make_unique<Notify>(); };
            {
                rt::CharacterRuntime notify(&app, ResolveCharacter(probe, master, &native), {}, &player);
                notify.AttachEventBus(bus);
                notify.Update(.1f);
                notify.Update(.1f);
                CHECK(notify.Machine().Current() == "Trial" && delivered == 0);
            }
            other.Dispatch();
            bus->Dispatch();
            CHECK(delivered == 4);
            bus->Dispatch();
            CHECK(delivered == 5);

            // 定義が同じ2体で、自分の発行回数と全員が受ける Scene 通知を独立に扱う。
            for (const bool selfOnly : {true, false})
            {
                auto scene = std::make_shared<EventBus>();
                scene->Registry().Register({"Test.Done"});
                scene->Registry().Register({"Test.Other"});
                auto data = master;
                data.sceneSlots = {{{"Test.Done", {}, 2}, {selfOnly ? SourceKind::Self : SourceKind::All}}};
                auto graph = events;
                graph.states.front().behavior = "ToyKit.Inactive";
                graph.states.front().implementation = "C++";
                rt::CharacterRuntime first(&app, ResolveCharacter(resolver, data, &graph), {}, nullptr);
                rt::CharacterRuntime second(&app, ResolveCharacter(resolver, data, &graph), {}, nullptr);
                first.AttachEventBus(scene);
                second.AttachEventBus(scene);
                auto source = first.GetBody().GetTargetHandle().InstanceId();
                for (int i = 0; i < 2; ++i) scene->EmitSignal("Test.Done", {}, {master.id, source});
                scene->Dispatch();
                CHECK(first.Machine().Current() == "Trial");
                first.Update(.1f);
                second.Update(.1f);
                CHECK(first.Machine().Current() == "Next");
                CHECK(second.Machine().Current() == (selfOnly ? "Trial" : "Next"));
            }

            // 同一の定義から作った個体を区別し、別シーンに通知を漏らさない。
            for (bool lua : {false, true})
            {
                auto local = std::make_shared<EventBus>();
                auto remote = std::make_shared<EventBus>();
                local->Registry().Register({"Test.Done"});
                remote->Registry().Register({"Test.Done"});
                local->Registry().Register({"Test.Other"});
                remote->Registry().Register({"Test.Other"});
                auto localSlot = local->ConnectSlot("Test.Done", [](const auto&) { CHECK(false); });
                auto listeners = events;
                listeners.states.front().behavior = "ToyKit.Inactive";
                listeners.states.front().implementation = "C++";
                auto spawn = [&](const auto& scene) {
                    auto actor = std::make_unique<rt::CharacterRuntime>(&app, ResolveCharacter(resolver, master, &listeners), AgentPlacement{}, nullptr);
                    actor->AttachEventBus(scene);
                    return actor;
                };
                auto first = spawn(local);
                auto second = spawn(local);
                auto outside = spawn(remote);
                struct Send : rt::Behavior
                {
                    EventScope destination;
                    explicit Send(EventScope target) : destination(target) {}
                    void Lifecycle(rt::BehaviorContext& ctx, rt::Phase phase) override
                    {
                        if (phase == rt::Phase::Enter)
                        {
                            ctx.EmitSignal({.event="Test.Done", .scope=destination});
                        }
                    }
                };
                auto send = [&](Prefab* target, EventScope destination) {
                    auto spec = resolver;
                    const auto route = destination == EventScope::Target ? "Target" : "Broadcast";
                    spec.registry.behaviors.at("ToyKit.Preset.Patrol").draftSource =
                        std::string("return {onEnter=function(self,ctx) ctx:emitSignal('Test.Done','") + route + "') end}";
                    spec.registry.behaviors["Test.Notify"].create = [destination](const auto&) {
                        return std::make_unique<Send>(destination);
                    };
                    auto actor = std::make_unique<rt::CharacterRuntime>(&app, ResolveCharacter(spec, master, lua ? &events : &native), AgentPlacement{}, target);
                    actor->AttachEventBus(local);
                    return actor;
                };
                auto sender = send(&first->GetBody(), EventScope::Target);
                sender->SetTarget(&second->GetBody());
                first->Update(.1f);
                CHECK(first->Machine().Current() == "Trial");
                local->Dispatch();
                first->Update(.1f);
                second->Update(.1f);
                sender->Update(.1f);
                CHECK(first->Machine().Current() == "Next" && first->Reason() == "Test.Done");
                CHECK(second->Machine().Current() == "Trial" && sender->Machine().Current() == "Trial");

                send(nullptr, EventScope::Target);
                send(&outside->GetBody(), EventScope::Target);
                send(&second->GetBody(), EventScope::Target);
                second.reset();
                second = spawn(local);
                local->Dispatch();
                second->Update(.1f);
                CHECK(second->Machine().Current() == "Trial");

                auto alarm = send(nullptr, EventScope::Broadcast);
                local->Dispatch();
                remote->Dispatch();
                for (auto* actor : {sender.get(), second.get(), alarm.get()})
                {
                    actor->Update(.1f);
                    CHECK(actor->Machine().Current() == "Next");
                }
                outside->Update(.1f);
                CHECK(outside->Machine().Current() == "Trial");
            }

            // 通常のイベントが先に書かれても、観測条件による Reset を優先する。
            events.transitions.push_back({"Trial", "Wrong", "ToyKit.AfterDelay", rt::Operation::Reset});
            probe.registry.behaviors.at("ToyKit.Preset.Patrol").draftSource =
                "return {onEnter=function(self,ctx) ctx:emitSignal('Test.Done') end}";
            probe.registry.conditions.at("ToyKit.AfterDelay") = [](const rt::Observation&) { return true; };
            rt::CharacterRuntime reset(&app, ResolveCharacter(probe, master, &events), {}, &player);
            reset.Update(.1f);
            CHECK(reset.Machine().Current() == "Wrong" && reset.Reason() == "ToyKit.AfterDelay");
        }
        rt::CharacterRuntime missing(&app, ResolveCharacter(resolver, master, &draft), {}, &player);
        missing.Update(.1f);
        CHECK(last == "ToyKit.Idle");
        for (const auto* language : {"Lua", "C++"})
        {
            draft.states.front().implementation = language;
            draft.states.front().parameters.clear();
            draft.states.front().behavior = "ToyKit.Preset.Idle";
            last.clear();
            rt::CharacterRuntime idle(&app, ResolveCharacter(resolver, master, &draft), {}, &player);
            idle.Update(.1f);
            CHECK(last == "ToyKit.Idle");
            {
                const auto saved = player.GetPosition();
                auto trial = [&](const char* name) {
                    draft.states.front().behavior = std::string("ToyKit.Preset.") + name;
                    return rt::CharacterRuntime(&app, ResolveCharacter(resolver, master, &draft), {}, &player);
                };
                auto step = [&](rt::CharacterRuntime& npc, float distance, const char* action, float dt = .1f) {
                    player.SetPosition(npc.GetBody().GetPosition() + Vector3(distance, 0, 0));
                    last.clear();
                    npc.Update(dt);
                    app.GetActorManager()->Update(dt, false);
                    CHECK(npc.GetBehavior()->Diagnostic().empty());
                    CHECK(last == action);
                    return GetDistanceXZ(npc.GetBody(), player.GetPosition());
                };
                auto patrolRegistry = resolver;
                int visits = 0;
                patrolRegistry.registry.services["Patrol"] = [&](Character&, const auto&) { ++visits; return true; };
                draft.states.front().behavior = "ToyKit.Preset.Patrol";
                rt::CharacterRuntime patrol(&app, ResolveCharacter(patrolRegistry, master, &draft), {}, &player);
                step(patrol, 5, "ToyKit.Patrol");
                CHECK(visits == 1);
                draft.states.front().behavior = "ToyKit.Preset.PatrolOrWatch";
                rt::CharacterRuntime village(&app, ResolveCharacter(patrolRegistry, master, &draft), {}, &player);
                step(village, 5, "ToyKit.Patrol");
                CHECK(visits == 2);
                auto territory = trial("Territorial");
                CHECK(step(territory, 6, "ToyKit.AdjustDistance") < 6);
                step(territory, 15, "ToyKit.WalkToOffset");
                auto follow = trial("Follow");
                step(follow, 3, "ToyKit.Idle");
                CHECK(std::abs(step(follow, 4, "ToyKit.AdjustDistance") - 3.7f) < .001f);
                CHECK(std::abs(step(follow, 10, "ToyKit.RunToTarget") - 9.2f) < .001f);
                step(follow, 8, "ToyKit.RunToTarget");
                step(follow, 6, "ToyKit.AdjustDistance");
                step(follow, 3, "ToyKit.AdjustDistance");
                step(follow, 2, "ToyKit.Idle");
                auto watch = trial("WatchTarget");
                step(watch, 9, "ToyKit.Idle");
                step(watch, 8, "ToyKit.FaceTarget");
                CHECK(watch.GetBody().GetForward().x > 0 && watch.GetBody().GetForward().x < .99f);
                step(watch, 8, "ToyKit.FaceTarget");
                CHECK(watch.GetBody().GetForward().x > .99f);

                auto flee = trial("Flee");
                step(flee, 6, "ToyKit.Idle");
                CHECK(step(flee, 4, "ToyKit.Flee") == 4);
                CHECK(step(flee, 4, "ToyKit.Flee") > 4);
                step(flee, 6, "ToyKit.Flee");
                step(flee, 10, "ToyKit.Idle");

                auto shy = trial("Shy");
                CHECK(step(shy, 2, "ToyKit.AdjustDistance", 2) == 5);
                CHECK(shy.GetBody().GetForward().x > .99f);
                step(shy, 5, "ToyKit.FaceTarget");
                CHECK(step(shy, 9, "ToyKit.AdjustDistance", 3) == 5);

                auto curious = trial("Curious");
                step(curious, 11, "ToyKit.Idle");
                CHECK(step(curious, 4, "ToyKit.AdjustDistance", 2) == 2);
                CHECK(step(curious, 1, "ToyKit.FaceTarget") == 1);

                auto keep = trial("KeepDistance");
                CHECK(step(keep, 2, "ToyKit.AdjustDistance", 2) == 3);
                CHECK(step(keep, 8, "ToyKit.AdjustDistance", 2) == 7);
                step(keep, 7, "ToyKit.FaceTarget");
                auto playful = trial("Playful");
                CHECK(step(playful, 4, "ToyKit.AdjustDistance", 1) == 2);
                step(playful, 2, "ToyKit.Strafe", 1.5f);
                CHECK(std::abs(playful.GetBody().GetPosition().z) > .1f);
                CHECK(step(playful, 2, "ToyKit.AdjustDistance", 1) > 4.9f);

                auto guard = trial("Territorial");
                step(guard, 8, "ToyKit.AdjustDistance", 1);
                CHECK(guard.GetBody().GetPosition().x == 5);
                // 相手との距離は6だが、出現地点からは11なので帰還を開始する。
                step(guard, 6, "ToyKit.WalkToOffset");
                step(guard, 3, "ToyKit.WalkToOffset");
                CHECK(guard.GetBody().GetPosition().x < 5);

                auto lazy = trial("Lazy");
                step(lazy, 2, "ToyKit.Idle");
                step(lazy, 2, "ToyKit.WalkToOffset", 8);
                step(lazy, 2, "ToyKit.Idle", 2);

                draft.states.front().parameters = {{"fleeChance", 1}};
                auto timid = trial("Timid");
                step(timid, 4, "ToyKit.FaceTarget");
                step(timid, 4, "ToyKit.Flee", 1);
                step(timid, 10, "ToyKit.Idle");
                draft.states.front().parameters.clear();

                draft.states.push_back({"Greeting", "ToyKit.Inactive", {}, {}, "C++"});
                draft.transitions = {{"Trial", "Greeting", "Character.Greeted", rt::Operation::Change, rt::TransitionTrigger::Event}};
                auto friendly = trial("Friendly");
                auto friendlyBus = std::make_shared<EventBus>();
                friendly.AttachEventBus(friendlyBus);
                step(friendly, 4, "ToyKit.AdjustDistance", 1);
                step(friendly, 2, "ToyKit.FaceTarget");
                friendlyBus->Dispatch();
                friendly.Update(.1f);
                CHECK(friendly.Machine().Current() == "Greeting");
                draft.transitions.clear();
                draft.states.pop_back();

                for (auto* npc : {&watch, &flee, &shy, &curious, &keep, &timid, &playful})
                {
                    npc->SetTarget(nullptr);
                    last.clear();
                    npc->Update(.1f);
                    CHECK(last == "ToyKit.Idle");
                }
                player.SetPosition(saved);
            }
            draft.states.front().behavior = "ToyKit.Preset.Wander";
            draft.states.front().parameters = {{"radius", 2}, {"waitMin", 0}, {"waitMax", 0},
                                               {"walkMin", 1}, {"walkMax", 1}};
            auto walker = master;
            rt::CharacterRuntime wander(&app, ResolveCharacter(resolver, walker, &draft), {}, &player);
            for (int i = 0; i < 10; ++i)
            {
                wander.Update(.1f);
            }
            CHECK(GetDistanceXZ(wander.GetBody(), Vector3::Zero) > 1.5f);
            for (int i = 0; i < 20; ++i)
            {
                wander.Update(.1f);
            }
            CHECK(wander.GetBehavior()->Diagnostic().empty());
        }
    }
    for (const auto* language : {"Lua", "C++"})
    {
        auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), master);
        auto& registry = resolver.registry;
        int waypoint = 0;
        registry.services["Patrol"] = [&](Character&, const auto&) { ++waypoint; return true; };
        auto graph = rt::ReadDefinition("Game/OniTaiji/KitGear/StateGraphs/Master.json");
        graph.states.at(1).implementation = language;
        rt::CharacterRuntime guide(&app, ResolveCharacter(std::move(resolver), master, &graph), {}, &player);
        guide.Update(.1f);
        CHECK(waypoint == 1);
        guide.SetDialogue(true);
        CHECK(guide.GetBody().IsPlayingAnimationOnce());
        guide.Update(.5f);
        CHECK(guide.Machine().Current() == "Dialogue" && waypoint == 1);
        guide.SetDialogue(false);
        CHECK(guide.Actions().Active().empty());
        CHECK(guide.Machine().Current() == "Roam" && guide.Machine().Elapsed() == .1f);
        guide.Update(.1f);
        CHECK(waypoint == 2);
    }
}

void CheckSkyAndWeather(toy::Application& app)
{
    toy::Actor actor(&app);
    auto* env = app.GetEnvironmentSystem();
    CHECK(!env->Active());
    auto lights = app.GetRenderer()->GetLightingManager();
    const auto ambient = lights->GetAmbientColor();
    env->SetWeather(toy::WeatherType::RAIN, .5f);
    CHECK(env->State().overlay.rain == .2f && env->EffectSeconds() == 0);
    env->Clear();
    CHECK(!env->Active() && lights->GetAmbientColor() == ambient);
    auto* clock = app.GetTimeOfDaySystem();
    const auto before = *clock;
    clock->SetTime(12, 13);
    env->SetWeather(toy::WeatherType::RAIN, .25f);
    {
        toy::kit::EnvironmentRuntime scene(app);
        auto& d = scene.Settings();
        d.time.restoreOnExit = true;
        d.time.hour = 22;
        d.sky = toy::SkyMode::Space;
        d.lighting.automatic = false;
        d.lighting.intensity = .35f;
        scene.Apply(true);
        CHECK(clock->GetHour() == 22 && lights->GetSunIntensity() == .35f);
        CHECK(env->State().overlay.rain == 0);
    }
    CHECK(clock->GetHour() == 12 && clock->GetMinute() == 13);
    CHECK(env->State().overlay.rain == .1f);
    env->Clear();
    {
        toy::kit::EnvironmentRuntime scene(app);
        scene.Settings().time.hour = 17;
        scene.Apply(true);
    }
    CHECK(clock->GetHour() == 17 && !env->Active());
    *clock = before;
    auto* sky = actor.CreateComponent<toy::SpaceDomeComponent>();
    toy::RenderQueue queue;
    sky->GatherRenderItems(queue);
    CHECK(queue.Items().size() == 1);
    const auto& item = queue.Items().front();
    CHECK(item.type == toy::RenderItemType::SkyDome);
    CHECK(queue.GetSkyDomePayload(item.payloadIndex).space);
    const auto* renderer = app.GetRenderer();
    CHECK(item.world.GetTranslation() == renderer->GetInvViewMatrix().GetTranslation());
    const auto expected = renderer->GetViewMatrix() * renderer->GetProjectionMatrix();
    for (int row = 0; row < 4; ++row)
    {
        for (int col = 0; col < 4; ++col)
        {
            CHECK(item.viewProj.mat[row][col] == expected.mat[row][col]);
        }
    }

    queue.Clear();
    constexpr float amounts[][4] = {
        {0,0,0,0}, {0,0,0,1}, {0,.1f,0,0}, {.4f,.3f,0,0}, {.7f,.4f,0,0}, {0,.6f,.8f,0}
    };
    for (int i = 0; i < 6; ++i)
    {
        env->SetWeather(static_cast<toy::WeatherType>(i));
        CHECK(env->State().overlay.rain == amounts[i][0]);
        CHECK(env->State().overlay.mist == amounts[i][1]);
        CHECK(env->State().overlay.snow == amounts[i][2]);
        CHECK(env->State().overlay.flare == amounts[i][3]);
    }
    for (auto* visual : renderer->VisualComponents())
    {
        if (auto* overlay = dynamic_cast<toy::WeatherOverlayComponent*>(visual))
        {
            overlay->GatherRenderItems(queue);
        }
    }
    CHECK(queue.Items().size() == 1);
    CHECK(queue.GetOverlayPayload(queue.Items().front().payloadIndex).snowAmount == .8f);
    env->Clear();
}

void CheckFootPlane(toy::Application& app)
{
    auto& terrain = app.GetPhysWorld()->Terrain();
    terrain.SetPolygons({{Vector3(-20,-10,-20), Vector3(0,0,20), Vector3(20,10,-20)}});
    toy::Actor actor(&app), water(&app);
    actor.SetPosition(Vector3(0, 2, 0));
    auto* ocean = water.CreateComponent<toy::OceanComponent>();
    ocean->SetFollowCamera(false);
    ocean->SetHeight(.25f);
    auto* grid = actor.CreateComponent<toy::GroundConformSpriteComponent>();
    grid->SetTexture(app.GetAssetManager()->GetSoftShadowTexture());
    grid->SetSize(4, 4);
    grid->SetGridDiv(4);
    grid->SetMaxDeltaFromCenter(2);
    grid->SetGroundLift(.2f);
    toy::FootSpriteComponent* sprite = grid;
    auto check = [&](float level, float extent = 100.f) {
        toy::RenderQueue queue;
        sprite->GatherRenderItems(queue);
        const auto* mesh = queue.Items().at(0).geometry.ptr;
        const auto* bytes = static_cast<const unsigned char*>(mesh->GetVertexData());
        for (unsigned i = 0; i < mesh->GetVertexCount(); ++i)
        {
            float p[3];
            std::memcpy(p, bytes + i * mesh->GetVertexStrideBytes(), sizeof(p));
            float y = .5f * p[0];
            if (std::abs(p[0]) <= extent && std::abs(p[2]) <= extent)
            {
                y = std::max(y, level);
            }
            CHECK(std::abs(p[1] - y - .2f) < .001f);
        }
    };
    check(-10);
    sprite->SetFitToGroundPlane(true);
    check(.25f);
    ocean->SetHeight(1.5f);
    check(1.5f);
    ocean->SetSize(2);
    check(1.5f, 1);
    ocean->SetVisible(false);
    check(-10);
    ocean->SetVisible(true);
    ocean->SetHeight(3);
    check(-10);
    actor.SetPosition(Vector3(0, 4, 0));
    check(3, 1);
    sprite->SetFitToGroundPlane(false);
    check(-10);
    terrain.SetPolygons({});
}

void CheckSimpleShadow(toy::Application& app)
{
    auto* physics = app.GetPhysWorld();
    // 勾配 1/2 の床。上方の別の面に影が飛ばず、端も地面から離れないこと。
    physics->Terrain().SetPolygons({
        {Vector3(-20,-10,-20), Vector3(0,0,20), Vector3(20,10,-20)},
        {Vector3(-20,20,-20), Vector3(0,20,20), Vector3(20,20,-20)}
    });
    toy::Actor actor(&app);
    ObjectDesc data;
    data.simpleShadow = true;
    data.shadowAlpha = .45f;
    const toy::Cube bounds{Vector3(-4,0,-4), Vector3(4,8,4)};
    ApplyObjectShadow(actor, data, bounds, false);
    auto* shadow = actor.GetComponent<toy::FootSpriteComponent>();
    CHECK(shadow && shadow->GetTexture() == app.GetAssetManager()->GetSoftShadowTexture());
    toy::RenderQueue queue;
    for (float scale : {1.f, .5f})
    {
        actor.SetScale(scale);
        queue.Clear();
        shadow->GatherRenderItems(queue);
        const auto& item = queue.Items().at(0);
        CHECK(item.depthTest && !item.depthWrite && item.blend == toy::BlendMode::Alpha);
        CHECK(queue.GetUnlitQuadPayload(item.payloadIndex).opacity == .45f);
        const auto* grid = item.geometry.ptr;
        CHECK(grid && grid->GetVertexCount() >= 16 && grid->GetVertexData());
        const auto* bytes = static_cast<const unsigned char*>(grid->GetVertexData());
        float maxX = 0;
        for (unsigned i = 0; i < grid->GetVertexCount(); ++i)
        {
            float pos[3];
            std::memcpy(pos, bytes + i * grid->GetVertexStrideBytes(), sizeof(pos));
            CHECK(std::abs(pos[1] - .5f * pos[0] - .025f) < .001f);
            maxX = std::max(maxX, pos[0]);
        }
        CHECK(std::abs(maxX - 4.f * scale) < .001f);
    }
    const auto lights = app.GetRenderer()->GetLightingManager();
    const auto original = lights->GetDirectionalLight();
    const auto intensity = lights->GetSunIntensity();
    lights->SetSunIntensity(1.f);
    lights->SetLightDiffuseColor(Vector3::One);
    data.shadowMode = SimpleShadowMode::Directional;
    data.maxStretch = 3.f;
    ApplyObjectShadow(actor, data, bounds, false);
    auto checkProjection = [&](Vector3 source, float minX, float maxX) {
        lights->SetLightDirection(source, Vector3::Zero);
        queue.Clear();
        shadow->GatherRenderItems(queue);
        const auto& item = queue.Items().at(0);
        const auto* grid = item.geometry.ptr;
        const auto* bytes = static_cast<const unsigned char*>(grid->GetVertexData());
        float left = 0, right = 0;
        bool center = false;
        for (unsigned i = 0; i < grid->GetVertexCount(); ++i)
        {
            float v[3];
            std::memcpy(v, bytes + i * grid->GetVertexStrideBytes(), sizeof(v));
            CHECK(std::abs(v[1] - .5f * v[0] - .025f) < .001f);
            center |= std::abs(v[0]) < .001f && std::abs(v[2]) < .001f;
            left = std::min(left, v[0]);
            right = std::max(right, v[0]);
        }
        CHECK(center && std::abs(left - minX) < .001f && std::abs(right - maxX) < .001f);
        return queue.GetUnlitQuadPayload(item.payloadIndex).opacity;
    };
    const float noon = checkProjection(Vector3::UnitY, -2, 2);
    CHECK(checkProjection(Vector3(-1,1,0), -2, 4) < noon);
    // 位置も長さも同じまま光の向きを反転して、頂点の再計算を確認する。
    checkProjection(Vector3(1,1,0), -4, 2);
    checkProjection(Vector3(-10,1,0), -2, 6);
    checkProjection(Vector3(-1,0,0), -2, 2);
    lights->SetSunIntensity(0.f);
    CHECK(checkProjection(Vector3(-10,1,0), -2, 2) < noon * .5f);
    lights->SetSunIntensity(1.f);
    data.shadowMode = SimpleShadowMode::Contact;
    ApplyObjectShadow(actor, data, bounds, false);
    CHECK(checkProjection(Vector3(1,1,0), -2, 2) == data.shadowAlpha);
    lights->SetDirectionalLight(original);
    lights->SetSunIntensity(intensity);
    data.simpleShadow = false;
    ApplyObjectShadow(actor, data, bounds, false);
    queue.Clear();
    shadow->GatherRenderItems(queue);
    CHECK(queue.Items().empty());
    physics->Terrain().SetPolygons({});
}

void CheckCharacterLights(toy::Application& app)
{
    const auto& registered = app.GetRenderer()->GetLightingManager()->GetPointLights();
    const auto initial = registered.size();
    {
        auto master = character::ReadCharacter("Game/OniTaiji/KitGear/Characters/Master.json");
        // 移動に追従する真下向きのライトをテスト用に設定する。
        master.appearance.lights = {{.light = {.name = "MasterSpot", .type = LocalLightType::Spot,
                                              .position = Vector3(0, 5, 0), .castShadow = true}}};
        Character body(&app, character::MakeNPCCreateInfo(master));
        body.SetPosition(Vector3(2, 3, 4));
        auto* spot = body.GetActorHandle().Resolve()->GetComponent<toy::SpotLightComponent>();
        CHECK(spot && spot->GetCastShadow() && spot->IsEnabled() && registered.size() == initial + 1);
        namespace rt = toy::kit::runtime;
        rt::CharacterRegistry registry;
        registry.Standard(master);
        rt::ActionController controller;
        registry.RegisterBinding("Test.Light", "SetLight");
        controller.actions.emplace("Test.Light", registry.actions.at("Test.Light"));
        rt::BehaviorContext ctx{body, {}, controller};
        ctx.allowed = {"Test.Light"};
        auto script = rt::MakeLuaStateBehavior({}, "Lights", std::make_shared<const std::string>(R"lua(
            return {
                onEnter=function(self, ctx)
                    assert(ctx:request("Test.Light", {name="missing", enabled=true}) == "Rejected")
                    assert(ctx:request("Test.Light", {name="MasterSpot", enabled=false}) == "Started")
                end,
                onExit=function(self, ctx)
                    ctx:request("Test.Light", {name="MasterSpot", enabled=true})
                end
            }
        )lua"));
        CHECK(script->PrepareEnter().empty());
        script->Lifecycle(ctx, rt::Phase::Enter);
        CHECK(script->Diagnostic().empty() && !spot->IsEnabled());
        script->Lifecycle(ctx, rt::Phase::Exit);
        CHECK(script->Diagnostic().empty() && spot->IsEnabled() && registered.size() == initial + 1);
        auto invalid = rt::MakeLuaStateBehavior({}, "Invalid", std::make_shared<const std::string>(R"lua(
            return {onEnter=function(self,ctx)
                ctx:request("Test.Light", {name="MasterSpot", enabled="false"})
            end}
        )lua"));
        CHECK(invalid->PrepareEnter().empty());
        invalid->Lifecycle(ctx, rt::Phase::Enter);
        CHECK(!invalid->Diagnostic().empty() && spot->IsEnabled());
        CHECK(spot->GetPosition() == Vector3(2, 8, 4));
        CHECK(spot->GetDirection() == Vector3(0, -1, 0));
        body.SetVisible(false);
        CHECK(!spot->IsEnabled());
    }
    app.GetActorManager()->Finalize();
    CHECK(registered.size() == initial);

    {
        auto momotaro = character::ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json");
        auto& entries = momotaro.appearance.lights;
        entries = {{.bone = "hand_R", .light = {.name = "Torch"}},
                   {.bone = "hand_R", .light = {.name = "Beam", .type = LocalLightType::Spot,
                                               .position = Vector3(0, .2f, 0), .target = Vector3::UnitZ}}};
        Character body(&app, character::MakePlayerCreateInfo(momotaro));
        auto* actor = body.GetActorHandle().Resolve();
        auto* skin = actor->GetComponent<toy::SkeletalMeshComponent>();
        auto* point = actor->GetComponent<toy::PointLightComponent>();
        auto* spot = actor->GetComponent<toy::SpotLightComponent>();
        CHECK(skin && point && spot && point != spot);
        skin->Animation()->Play(momotaro.ResolveMotions().idle);
        auto pose = [&] {
            Matrix4 joint;
            CHECK(skin->BoneWorld("hand_R", joint));
            CHECK(point->IsEnabled() && spot->IsEnabled());
            const auto origin = Vector3::Transform(entries[1].light.position, joint);
            const auto target = Vector3::Transform(entries[1].light.target, joint);
            CHECK((point->GetPosition() - joint.GetTranslation()).Length() < .0001f);
            CHECK((spot->GetPosition() - origin).Length() < .0001f);
            CHECK((spot->GetDirection() - Vector3::Normalize(target - origin)).Length() < .0001f);
            return origin;
        };
        skin->Animation()->Update(.01f);
        const auto first = pose();
        CHECK(body.SetLightEnabled("Torch", false) && !point->IsEnabled() && spot->IsEnabled());
        CHECK(body.SetLightEnabled("Torch", true));
        skin->Animation()->Update(.25f);
        CHECK((pose() - first).Length() > .00001f);
        body.SetPosition(Vector3(4, 2, 3));
        body.SetRotation(Quaternion(Vector3::UnitY, Math::ToRadians(55)));
        skin->SetLocalScale(1.5f);
        pose();

        toy::Actor preview(&app);
        auto* model = preview.CreateComponent<toy::SkeletalMeshComponent>();
        model->SetMesh(skin->GetMesh());
        model->Animation()->Play(momotaro.ResolveMotions().idle);
        model->Animation()->Update(.1f);
        character_designer::LightPanel panel;
        panel.Load(*model, entries);
        panel.Load(*model, entries);
        CHECK(registered.size() == initial + 4 && panel.Issue(entries).empty());
        DrawPreview([&] { panel.Draw(*model, entries); });
        entries[0].bone = "missing_joint";
        panel.Load(*model, entries);
        CHECK(!panel.Issue(entries).empty());
        CHECK(!preview.GetComponent<toy::PointLightComponent>()->IsEnabled());
        panel.Load(*model, {});
        CHECK(registered.size() == initial + 2);
        pose();
    }
    app.GetActorManager()->Finalize();
    CHECK(registered.size() == initial);
}

void CheckLocalLights(toy::Application& app)
{
    auto manager = app.GetRenderer()->GetLightingManager();
    const auto& lights = manager->GetPointLights();
    const auto initial = lights.size();
    {
        toy::Actor owner(&app);
        owner.SetPosition(Vector3(1, 2, 3));
        owner.SetRotation(Quaternion(Vector3::UnitY, Math::ToRadians(90)));
        owner.SetScale(2);
        LocalLightDesc d{.type = LocalLightType::Spot, .position = Vector3(0, 1, 0), .target = Vector3::Zero};
        auto* lamp = ApplyLocalLight(owner, d);
        CHECK(lamp->GetPosition() == Vector3(1, 4, 3));
        CHECK(dynamic_cast<toy::SpotLightComponent*>(lamp)->GetDirection() == Vector3(0,-1,0));
        CHECK(ApplyLocalLight(owner, d, lamp) == lamp);
        d.type = LocalLightType::Point;
        ApplyLocalLight(owner, d, lamp);
        CHECK(lights.size() == initial + 1);

        auto fx = LoadParticle(DefinitionPaths(*app.GetAssetManager()), "FireBall");
        fx.light = LocalLightDesc{};
        auto* effect = AttachParticle(owner, fx, {.offset = Vector3::UnitX});
        CHECK(effect && lights.size() == initial + 2);
        auto* light = lights.back();
        CHECK(light->IsEnabled() && light->GetPosition() == effect->GetEmitterPosition());
        effect->Pause();
        CHECK(light->IsEnabled());
        effect->Resume();
        effect->Stop();
        CHECK(light->IsEnabled());
        effect->OnUpdate(fx.desc.particle.lifetime + .1f);
        CHECK(!light->IsEnabled());
        app.GetRenderer()->WaitIdle();
        effect->Restart();
        CHECK(light->IsEnabled());
        effect->Clear();
        CHECK(!light->IsEnabled());
        app.GetRenderer()->WaitIdle();
        CHECK(AttachParticle(owner, fx, {}, effect) == effect && lights.back() == light && light->IsEnabled());
        app.GetRenderer()->WaitIdle();
        fx.light->type = LocalLightType::Spot;
        CHECK(AttachParticle(owner, fx, {}, effect) == effect && lights.size() == initial + 2);
        CHECK(dynamic_cast<toy::SpotLightComponent*>(lights.back()));
        app.GetRenderer()->WaitIdle();
        CHECK(AttachParticle(owner, fx, {.useLight = false}, effect) == effect && lights.size() == initial + 1);
        std::vector<toy::PointLightComponent*> slots;
        SyncLocalLights(owner, std::vector<LocalLightDesc>(toy::kMaxScenePointLights), slots);
        CHECK(manager->BuildLightData(Matrix4::Identity).numPointLights == toy::kMaxScenePointLights);
        SyncLocalLights(owner, {}, slots);
        CHECK(lights.size() == initial + 1);
        app.GetRenderer()->WaitIdle();
    }
    CHECK(lights.size() == initial);
    {
        ProjectileCreateInfo desc;
        desc.effect.particle = LoadParticle(DefinitionPaths(*app.GetAssetManager()), "FireBall");
        CHECK(desc.effect.particle->light.has_value());
        desc.effect.light = LocalLightDesc{.type = LocalLightType::Spot};
        TestProjectile ball(&app, desc);
        CHECK(lights.size() == initial + 1 && !lights.back()->IsEnabled());
        ball.SetVisible(true);
        CHECK(lights.back()->IsEnabled() && dynamic_cast<toy::SpotLightComponent*>(lights.back()));
        ball.SetVisible(false);
        CHECK(!lights.back()->IsEnabled());
        app.GetRenderer()->WaitIdle();
    }
    app.GetActorManager()->Finalize();
    CHECK(lights.size() == initial);
}

void CheckFlightEditor(toy::Application& app)
{
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("ProjectileEditor_" + std::to_string(SDL_GetTicksNS()));
    const auto projection = app.GetRenderer()->GetProjectionMatrix();
    const auto view = app.GetRenderer()->GetViewMatrix();
    studio::projectile_editor::Editor editor(app);
    editor.paths = game_entry::ProjectData("Game/OniTaiji");
    const auto project = root / "Game/Test";
    fs::create_directories(project / "KitGear");
    const game_entry::ProjectData paths(project);
    editor.particles = ListParticleIds(editor.paths);
    editor.Open("Game/OniTaiji/KitGear/Projectiles/Heal.json");
    CHECK(editor.draft.particle == "Heal" && editor.draft.LifeTime() == 2.f);
    editor.Start();
    CHECK(editor.effect && editor.effect->Count() == 1 && editor.effect->IsGrouped());
    const auto& glow = editor.effect->Shot(0);
    CHECK(!glow.GetActorHandle().Resolve()->GetComponent<toy::ColliderComponent>());
    CHECK((glow.GetPosition() - Vector3(0, 5, 2)).LengthSq() < .00001f);
    for (int frame = 1; frame <= 16; ++frame)
    {
        const float time = frame * .125f;
        editor.center = Vector3(time, 1, -time);
        editor.Update(.125f);
        CHECK(editor.effect && editor.diagnostic.empty());
        const float angle = Math::ToRadians(480.f * time);
        const auto offset = Vector3(2 * std::sin(angle), 5 - time * 2.5f, 2 * std::cos(angle));
        CHECK((glow.GetPosition() - editor.center - offset).LengthSq() < .00001f);
    }
    // 同じ演出を複数弾にしても、中心と高度を共有し、位相差を維持する。
    editor.draft.orbit->count = 4;
    editor.Start();
    editor.Update(.25f);
    CHECK(editor.effect->Count() == 4);
    const auto opposite = editor.effect->Shot(0).GetPosition() + editor.effect->Shot(2).GetPosition();
    CHECK((opposite - (editor.center + Vector3(0,4.375f,0))*2).LengthSq() < .00001f);
    DrawPreview([&] { editor.Draw(); });
    editor.Open("Game/OniTaiji/KitGear/Projectiles/OrbitVolley.json");
    editor.Start();
    editor.Update(.016f);
    CHECK(editor.effect->Count() == 8 && editor.Lock() && editor.diagnostic.empty());
    const auto impact = editor.draft.impact.value();
    CHECK(impact.particle == "Explosion" && impact.damage == 6 && impact.lingerSec == .6f);
    const auto position = editor.effect->Shot(0).GetPosition();
    editor.PreviewImpact(false);
    CHECK(!editor.effect && editor.lingering && editor.impactEffect);
    CHECK(editor.impactEffect->GetPosition() == position);
    editor.PreviewImpact(true);
    CHECK(editor.impactEffect && editor.lingering);
    editor.Open("Game/OniTaiji/KitGear/Projectiles/FireBall.json");
    CHECK(editor.draft.particle == "FireBall" && editor.draft.impact == impact);
    // 保存先の作品だけで粒子、テクスチャ、命中音を解決できるようにする。
    for (const auto& id : {editor.draft.particle, impact.particle})
    {
        auto particle = LoadParticle(editor.paths, id);
        SaveParticle(paths, paths.Directory(DefinitionPaths::Particles) / (id + ".json"), particle);
        fs::create_directories(paths.Resolve(particle.texture).parent_path());
        fs::copy_file(editor.paths.Resolve(particle.texture), paths.Resolve(particle.texture), fs::copy_options::skip_existing);
    }
    fs::create_directories(paths.Resolve(impact.hitSE).parent_path());
    fs::copy_file(editor.paths.Resolve(impact.hitSE), paths.Resolve(impact.hitSE));
    editor.paths = paths;
    editor.id = "Volley";
    editor.draft.orbit = OrbitDesc{8, 2, .25f, .125f, 30, 120, true};
    editor.draft.motion = {4, 0, 3};
    editor.draft.groupScript = "Release.lua";
    editor.asset.groupSource = "return {onTick=function(self,ctx) if ctx.elapsed >= .25 then return 'Release' end return 'Orbit' end}";
    editor.draft.individualScript = "Straight.lua";
    editor.asset.individualSource = "return {onTick=function(self,ctx) if ctx.elapsed < .125 then return 'Stop' end return 'Straight' end}";
    editor.Save();
    const auto file = editor.document.File();
    editor.Open(file);
    CHECK(editor.scripts.size() == 2);
    const auto source = editor.asset.individualSource;
    editor.asset.individualSource += "\n-- edited";
    // JSON の保存を失敗させ、先に更新した Lua が元に戻ることを確認する。
    const auto blocker = file.string() + ".tmp";
    std::ofstream(blocker) << "busy";
    bool rejected = false;
    try { editor.Save(); } catch (const std::runtime_error&) { rejected = true; }
    CHECK(rejected && toy::kit::runtime::ResolveProjectile(paths, file).individualSource == source);
    fs::remove(blocker);
    editor.Save();
    CHECK(toy::kit::runtime::ResolveProjectile(paths, file).individualSource == editor.asset.individualSource);
    const auto original = toy::kit::runtime::ResolveProjectile(paths, file);
    editor.id = "VolleyCopy";
    editor.beforeSave = [](const fs::path&) { throw std::runtime_error("Destination open"); };
    rejected = false;
    try { editor.Save(); } catch (const std::runtime_error&) { rejected = true; }
    CHECK(rejected && editor.document.File() == file && editor.Dirty());
    CHECK(!fs::exists(ProjectileDocument::Destination(game_entry::ProjectData(root), "VolleyCopy")));
    CHECK(!fs::exists(paths.ProjectileScript("VolleyCopyIndividual.lua")));
    editor.beforeSave = {};
    editor.asset.individualSource += "\n-- independent copy";
    editor.Save();
    CHECK(toy::kit::runtime::ResolveProjectile(paths, file) == original);
    CHECK(toy::kit::runtime::ResolveProjectile(paths, editor.document.File()) == editor.asset);
    CHECK(editor.draft.individualScript == "VolleyCopyIndividual.lua");
    CHECK(editor.draft.groupScript == "VolleyCopyGroup.lua");
    editor.Open(file);
    editor.id = "VolleyShared";
    editor.shareLua = true;
    editor.Save();
    CHECK(toy::kit::runtime::ResolveProjectile(paths, editor.document.File()) == original);
    studio::projectile_editor::Editor peer(app);
    peer.paths = paths;
    peer.Open(file);
    editor.scriptSaved = [&](const auto& name, const auto& code) { CHECK(peer.AcceptScript(name, code)); };
    editor.asset.individualSource += "\n-- shared update";
    editor.Save();
    CHECK(!peer.Dirty() && peer.asset == toy::kit::runtime::ResolveProjectile(paths, file));
    peer.asset.individualSource += "\n-- local change";
    CHECK(!peer.AcceptScript(peer.draft.individualScript, source));
    CHECK(peer.Dirty() && peer.asset.individualSource.ends_with("-- local change"));
    editor.scriptSaved = {};
    editor.Open(file);
    editor.aiming = false;
    editor.Start();
    CHECK(editor.effect->Count() == 8 && editor.effect->IsGrouped());
    DrawPreview([&] { editor.Draw(); });

    const auto flight = toy::kit::runtime::ResolveProjectile(paths, file);
    auto pattern = MakeGroupBehavior(flight);
    ProjectileGroup group(pattern);
    const auto data = character::ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json");
    Character shooter(&app, character::MakePlayerCreateInfo(data));
    const auto catalog = std::make_shared<ParticleCatalog>(ReadParticleCatalog(paths));
    const auto particles = ResolveProjectileParticles(*catalog, flight.desc);
    CHECK(particles.impact && particles.impact->id == impact.particle);
    EnvironmentDesc weather;
    weather.particles = {{.type = "FireBall"}, {.type = "FireBall", .offset = Vector3::UnitY}};
    auto environment = ResolveEnvironment(*catalog, weather);
    CHECK(environment.particles.size() == 1 && environment.particles.at("FireBall").light);
    {
        auto& assets = *app.GetAssetManager();
        const DefinitionPaths originalPaths(assets);
        paths.DefinitionPaths::Mount(assets);
        struct PresetScene final : IScene
        {
            PresetScene() : IScene("PresetTest") {}
        } scene;
        const auto dir = paths.Resolve(DefinitionPaths::Scene(scene.GetSceneID()));
        const auto presets = paths.Resolve(DefinitionPaths::EnvironmentPresets(scene.GetSceneID()));
        fs::create_directories(presets);
        std::ofstream(DefinitionPaths::SceneFileIn(dir, DefinitionPaths::SceneFile::Environment)) << EnvironmentJson({});
        std::ofstream(presets / "Flame.json") << EnvironmentJson(weather);
        std::ofstream(presets / "Broken.json") << "invalid";
        scene.Init({&app});
        CHECK(scene.Particles().contains("FireBall"));
        auto& env = scene.Editing().Environment();
        env.Runtime().Settings().time.hour = 7;
        CHECK(env.Save());
        env.Runtime().Settings().time.hour = 18;
        CHECK(env.CreatePreset("Evening"));
        env.Runtime().Settings().time.hour = 19;
        CHECK(scene.ReloadDefinitions(SceneReloadScope::CurrentEnvironment));
        CHECK(env.Document().PresetID() == "Evening" && env.Runtime().Settings().time.hour == 18);
        env.Runtime().Settings().time.hour = 19;
        CHECK(env.Save());
        fs::remove_all(paths.Directory(DefinitionPaths::Particles));
        fs::remove_all(dir);
        CHECK(scene.EnsureEnvironment().SwitchPreset("Default") && env.Runtime().Settings().time.hour == 7);
        CHECK(scene.EnsureEnvironment().SwitchPreset("Evening") && env.Runtime().Settings().time.hour == 19);
        CHECK(!env.HasUnsavedChanges() && scene.EnsureEnvironment().SwitchPreset("Default"));
        const auto& sceneLights = app.GetRenderer()->GetLightingManager()->GetPointLights();
        const auto initialLights = sceneLights.size();
        auto select = scene.EnvironmentHandler();
        CHECK(select("Flame"));
        CHECK(env.Document().PresetID() == "Flame" && !env.HasUnsavedChanges());
        CHECK(sceneLights.size() == initialLights + 2);
        CHECK(!select("Broken") && !select("Unknown"));
        CHECK(env.Document().PresetID() == "Flame");
        CHECK(select("Default") && sceneLights.size() == initialLights);
        CHECK(env.Document().Path() == (DefinitionPaths::SceneFileIn(dir, DefinitionPaths::SceneFile::Environment)).string());
        CHECK(!env.OpenPresetForEditing("Flame"));
        CHECK(select("Flame") && select("Default"));
        auto* first = scene.PlayParticle("FireBall", Vector3::Zero);
        auto* second = scene.PlayParticle("FireBall", Vector3::UnitY);
        CHECK(first && second && first != second);
        env.Runtime().Settings().time.hour = 9;
        CHECK(!scene.ReloadDefinitions(SceneReloadScope::CurrentEnvironment));
        CHECK(scene.ReloadDefinitions(SceneReloadScope::SpawnAssets));
        CHECK(env.HasUnsavedChanges() && env.Runtime().Settings().time.hour == 9);
        env.Reset();
        CHECK(!scene.PlayParticle("FireBall", Vector3::Zero));
        CHECK(!scene.Particles().contains("FireBall"));
        // 再生済みの 2 個は維持し、更新後のプリセットは古い光源を追加しない。
        CHECK(sceneLights.size() == initialLights + 2);
        CHECK(select("Flame"));
        CHECK(sceneLights.size() == initialLights + 2);
        CHECK(select("Default"));
        scene.Unload();
        originalPaths.Mount(assets);
    }
    const auto& lights = app.GetRenderer()->GetLightingManager()->GetPointLights();
    const auto before = lights.size();
    {
        EnvironmentRuntime runtime(app);
        runtime.SetSettings(std::move(environment));
        CHECK(lights.size() == before + 2);
        runtime.RestartParticles();
        CHECK(lights.size() == before + 2);
        app.GetRenderer()->WaitIdle();
    }
    CHECK(lights.size() == before);
    const auto info = ProjectileShot::MakeCreateInfo(particles, flight.desc, shooter, {});
    CHECK(info.colliderFlags == (toy::C_PLAYER_TEAM | toy::C_HITBOX));
    {
        const auto orc = character::ReadCharacter("Game/OniTaiji/KitGear/Characters/Orc.json");
        Character enemy(&app, character::MakeEnemyCreateInfo(orc, character::EnemyTargeting::Fixed));
        const auto hostile = ProjectileShot::MakeCreateInfo(particles, flight.desc, enemy, {});
        CHECK(hostile.colliderFlags == (toy::C_ENEMY_TEAM | toy::C_HITBOX));
        toy::Actor actor(&app);
        auto* part = actor.CreateComponent<toy::ColliderComponent>();
        ProjectileShots<> shots;
        int hits{};
        auto& shot = shots.Spawn([&] { ++hits; }, &app, Vector3::Zero, Vector3::UnitZ, nullptr, enemy, flight, hostile);
        part->SetFlags(toy::C_ENEMY_TEAM | toy::C_HURTBOX);
        shot.Body().OnCollision().Emit({part});
        CHECK(!shot.Body().HasHit());
        part->SetFlags(toy::C_PLAYER_TEAM | toy::C_HURTBOX);
        shot.Body().OnCollision().Emit({part});
        shots.Update(.01f, nullptr);
        CHECK(hits == 1 && !shots.Empty());
        app.GetActorManager()->Update(.4f, false);
        shots.Update(1.f, nullptr);
        CHECK(hits == 1 && shots.Empty());
    }
    CHECK(info.effect.particle && info.effect.particle->id == flight.desc.particle);
    CHECK(info.lifeTime == flight.desc.LifeTime() && info.colliderHalfSize == .5f);
    CHECK(info.hitParameters.GetInt("damage") == 6 && info.knockback == shooter.GetAttackKnockback());
    auto custom = flight.desc;
    custom.impact->inheritKnockback = false;
    custom.impact->colliderHalfSize = .75f;
    const auto changed = ProjectileShot::MakeCreateInfo(particles, custom, shooter, {{"damage", 12}});
    CHECK(!changed.knockback.enabled && changed.colliderHalfSize == .75f && changed.hitParameters.GetInt("damage") == 12);
    for (bool hurtbox : {false, true})
    {
        toy::Actor other(&app);
        auto* collider = other.CreateComponent<toy::ColliderComponent>();
        collider->SetFlags(hurtbox ? toy::C_ENEMY_TEAM | toy::C_HURTBOX : toy::C_WALL);
        ProjectileShot shot(&app, Vector3::Zero, Vector3::UnitZ, nullptr, shooter, flight, info);
        shot.Body().OnCollision().Emit({collider});
        CHECK(shot.Update(.01f, nullptr) == hurtbox);
        CHECK(shot.ImpactEffect() && !shot.IsFinished());
        const auto* explosion = shot.ImpactEffect();
        shot.Body().OnCollision().Emit({collider});
        CHECK(!shot.Update(.1f, nullptr) && shot.ImpactEffect() == explosion);
        app.GetActorManager()->Update(.4f, false);
        shot.Update(.3f, nullptr);
        CHECK(!shot.ImpactEffect() && !shot.IsFinished());
        shot.Update(.21f, nullptr);
        CHECK(shot.IsFinished());
    }
    std::vector<std::unique_ptr<ProjectileShot>> volley;
    for (int i = 0; i < pattern.Count(); ++i)
    {
        auto& ball = volley.emplace_back(std::make_unique<ProjectileShot>(&app, pattern.Slot(i).offset,
            Vector3::UnitZ, nullptr, shooter, flight, info));
        group.Attach(i, ball->Body());
    }
    for (int frame = 0; frame < 11; ++frame)
    {
        editor.Update(.125f);
        group.Update(.125f, Vector3::Zero);
        for (size_t i = 0; i < volley.size(); ++i)
        {
            volley[i]->Update(.125f, nullptr);
            CHECK(volley[i]->Body().GetPosition() == editor.effect->Shot(i).GetPosition());
        }
    }
    CHECK(group.Empty() && !editor.effect->IsGrouped());
    CHECK(editor.trails[0][2] == editor.trails[0][3]);
    CHECK(editor.trails[0].back().LengthSq() > 9);
    app.GetRenderer()->WaitIdle();
    app.GetCameraManager()->SetManualView(view);
    app.GetRenderer()->SetProjectionMatrix(projection);
    fs::remove_all(root);
}

void CheckProjectile(toy::Application& app)
{
    CheckFlightEditor(app);
    ProjectileCreateInfo desc;
    desc.colliderHalfSize = .5f;
    desc.colliderFlags = toy::C_PLAYER_TEAM | toy::C_HITBOX;
    desc.lifeTime = 1.f;
    toy::Actor wall(&app);
    auto* obstacle = wall.CreateComponent<toy::ColliderComponent>();
    obstacle->SetFlags(toy::C_WALL);

    {
        auto& terrain = app.GetPhysWorld()->Terrain();
        CHECK(terrain.PolygonCount() == 0);
        terrain.SetPolygons({{Vector3(-1, -1, 1), Vector3(1, -1, 1), Vector3(0, 1, 1.05f)}});
        TestProjectile crossing(&app, desc);
        crossing.StartMotion(Vector3::UnitZ, {.speed = 20});
        crossing.UpdateMotion(.1f);
        CHECK(crossing.HasHit() && !crossing.HasHitHurtbox());
        CHECK(std::abs(crossing.GetPosition().z - 1.025f) < .001f);
        terrain.SetPolygons({});
    }
    TestProjectile ball(&app, desc);
    auto* collider = ball.GetActor()->GetComponent<toy::ColliderComponent>();
    CHECK(!ball.GetActor()->GetComponent<toy::AgentMoveComponent>());
    ball.StartMotion(Vector3::UnitZ, {.speed = 4, .chargeSec = .5f});
    auto* move = ball.GetActor()->GetComponent<toy::AgentMoveComponent>();
    CHECK(move);
    ball.StartMotion(Vector3::UnitZ, {.speed = 4, .chargeSec = .5f});
    CHECK(ball.GetActor()->GetAllComponents<toy::AgentMoveComponent>().size() == 1);
    ball.UpdateMotion(.25f);
    ball.OnUpdate(.25f);
    ball.OnCollision().Emit({obstacle});
    CHECK(!ball.HasHit() && !collider->GetEnabled() && ball.GetPosition() == Vector3::Zero);
    ball.UpdateMotion(.25f);
    ball.OnUpdate(.25f);
    CHECK(collider->GetEnabled() && ball.GetPosition() == Vector3::Zero);
    move->SetIsMovable(false);
    ball.UpdateMotion(.25f);
    CHECK(ball.GetPosition() == Vector3::Zero);
    move->SetIsMovable(true);
    ball.UpdateMotion(.25f);
    CHECK(ball.GetPosition() == Vector3::UnitZ);

    ball.OnCollision().Emit({obstacle});
    ball.UpdateMotion(.25f);
    CHECK(ball.HasHit() && !ball.HasHitCharacter() && !collider->GetEnabled());
    CHECK(ball.GetPosition() == Vector3::UnitZ);

    desc.hitParameters = {{"damage", 7}, {"fire", 2}};
    const auto orc = character::ReadCharacter("Game/OniTaiji/KitGear/Characters/Orc.json");
    const auto status = runtime::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), orc).registry.status;
    // Actor の生成順だけを変える。複数接触では必ず最初の接触先だけが被弾する。
    for (int count : {1, 2})
    for (int shotIndex = 0; shotIndex <= count; ++shotIndex)
    {
        int received = 0;
        EventBus bus;
        Character shooter(&app, character::MakeNPCCreateInfo(orc));
        std::vector<Event> hits;
        auto slot = bus.ConnectSlot("Attack.Hit", [&](const Event& event) { hits.push_back(event); });
        std::unique_ptr<TestProjectile> shot;
        std::vector<std::unique_ptr<Character>> targets;
        for (int i = 0; i <= count; ++i)
        {
            if (i == shotIndex)
            {
                shot = std::make_unique<TestProjectile>(&app, desc);
                continue;
            }
            auto& target = *targets.emplace_back(std::make_unique<Character>(
                &app, character::MakeEnemyCreateInfo(orc, character::EnemyTargeting::Fixed)));
            target.BindStatus(status);
            target.OnDamaged().Connect([&bus, &target](const DamageEvent& hit) {
                toy::kit::detail::EmitDamageEvents(bus, target, "Enemy", hit);
            });
            target.OnAttackReceived().Connect([&](const AttackReceivedEvent& e) {
                CHECK(e.parameters == desc.hitParameters);
                ++received;
            });
            target.SetHitReceiver([](Character& body, const toy::IntParameters& hit) {
                body.SetInt("hp", body.GetStatus()->hp - hit.GetInt("damage").value() - hit.GetInt("fire").value());
            });
        }
        shot->SetShooter(shooter);
        shot->StartMotion(Vector3::UnitX, {.speed = 1});
        app.GetActorManager()->Update(.016f, false);
        auto* projectile = shot->GetActor()->GetComponent<toy::ColliderComponent>();
        CHECK(projectile->GetEnabled());
        // 物理判定と同じく双方に記録し、後から生成した敵を先に接触させる。
        for (auto it = targets.rbegin(); it != targets.rend(); ++it)
        {
            auto* hurt = (*it)->Hurtboxes().front();
            CHECK(hurt != (*it)->GetBodyCollider() && hurt->IsTrigger());
            projectile->Collided(hurt);
            hurt->Collided(projectile);
        }
        app.GetActorManager()->Update(.016f, false);
        CHECK(shot->HasHitCharacter() && !projectile->GetEnabled());
        app.GetActorManager()->Update(.016f, false);
        CHECK(received == 1 && hits.empty());
        bus.Dispatch();
        CHECK(hits.size() == 1 && hits.front().source.instanceId == shooter.GetTargetHandle().InstanceId());
        CHECK(hits.front().source.definitionId == orc.id && std::get<int64_t>(hits.front().payload.at("amount")) == 9);
        CHECK(std::get<std::string>(hits.front().payload.at("victimInstanceId")) ==
              std::to_string(targets.back()->GetTargetHandle().InstanceId()));
        for (const auto& target : targets)
        {
            const int damage = target == targets.back() ? 9 : 0;
            CHECK(target->GetStatus()->hp == orc.parameters.GetInt("maxHp").value() - damage);
        }
    }

    // 同一バッチの複数命中と致死打。失効した発射者と直接ダメージには攻撃成功を付けない。
    {
        EventBus bus;
        std::vector<std::string> delivered;
        std::vector<Connection> connections;
        for (const auto name : {"Character.Damaged", "Character.Died", "Attack.Hit"})
            connections.push_back(bus.ConnectSlot(name, [&](const Event& e) { delivered.push_back(e.name); }));
        Character victim(&app, character::MakeEnemyCreateInfo(orc, character::EnemyTargeting::Fixed));
        victim.BindStatus(status);
        auto shooter = std::make_unique<Character>(&app, character::MakeNPCCreateInfo(orc));
        const auto owner = shooter->GetTargetHandle();
        auto damage = [&] {
            toy::kit::detail::EmitDamageEvents(bus, victim, "Enemy", {1, victim.GetStatus()->hp, {}, owner});
        };
        damage();
        victim.SetInt("hp", 0);
        damage();
        shooter.reset();
        damage();
        bus.Dispatch();
        CHECK((delivered == std::vector<std::string>{"Character.Damaged", "Attack.Hit",
            "Character.Damaged", "Character.Died", "Attack.Hit", "Character.Damaged", "Character.Died"}));
    }

    // Character と通常の Prefab が重なった場合も、型に関係なく接触順で決める。
    for (bool objectFirst : {true, false})
    {
        Character enemyBody(&app, character::MakeEnemyCreateInfo(orc, character::EnemyTargeting::Fixed));
        TestProjectile shot(&app, desc);
        tests::Body object(app);
        auto* box = object.AddTarget(0, 0);
        auto* enemyBox = enemyBody.Hurtboxes().front();
        auto* attack = shot.GetActor()->GetComponent<toy::ColliderComponent>();
        int enemyHits = 0;
        enemyBody.OnAttackReceived().Connect([&](const auto&) { ++enemyHits; });
        app.GetActorManager()->Update(.016f, false);
        for (auto* target : {objectFirst ? box : enemyBox, objectFirst ? enemyBox : box})
        {
            attack->Collided(target);
            target->Collided(attack);
        }
        app.GetActorManager()->Update(.016f, false);
        CHECK(shot.HasHitHurtbox());
        CHECK(enemyHits == (objectFirst ? 0 : 1));
        CHECK(object.hits.size() == (objectFirst ? 1u : 0u));
    }

    toy::Actor enemy(&app);
    auto* hurt = enemy.CreateComponent<toy::ColliderComponent>();
    hurt->SetFlags(toy::C_ENEMY_TEAM | toy::C_HURTBOX);
    TestProjectile hit(&app, desc);
    hit.OnUpdate(.1f);
    hit.OnCollision().Emit({hurt});
    CHECK(hit.HasHitCharacter() && !hit.GetActor()->GetComponent<toy::ColliderComponent>()->GetEnabled());

    // グループの欠員、命中と離脱の競合、接線方向への引き継ぎを実アクターで確認する。
    for (bool lua : {false, true})
    {
        const OrbitDesc orbit{8, 2.f, 1.f, .125f};
        int ticks = 0;
        ProjectileBehavior controller = lua
            ? LuaProjectileBehavior("return {onTick=function(self,ctx) if ctx.elapsed >= 1 then return 'Release' end return 'Orbit' end}")
            : ProjectileBehavior([](const FlightContext& ctx) { return ctx.elapsed >= 1 ? "Release" : "Orbit"; });
        ProjectileGroup group(GroupBehavior(orbit, 4, [&](const FlightContext& ctx) {
            ++ticks;
            return controller(ctx);
        }));
        std::vector<std::unique_ptr<TestProjectile>> shots;
        desc.lifeTime = 3;
        for (int i = 0; i < 8; ++i)
        {
            auto& shot = shots.emplace_back(std::make_unique<TestProjectile>(&app, desc));
            shot->StartMotion(Vector3::UnitZ, {.speed = 4});
            group.Attach(i, *shot);
        }
        shots[3].reset();
        auto step = [&] {
            group.Update(.125f, Vector3::Zero);
            for (auto& shot : shots)
            {
                if (!shot) continue;
                shot->UpdateMotion(.125f);
                shot->OnUpdate(.125f);
            }
        };
        for (int i = 0; i < 7; ++i) step();
        shots[1]->OnCollision().Emit({hurt});
        const auto impact = shots[1]->GetPosition();
        step();
        const auto last = shots[0]->GetPosition();
        CHECK(ticks == 8 && !group.Empty() && std::abs(last.LengthSq() - 4.f) < .0001f);
        CHECK((shots[4]->GetPosition() + last).LengthSq() < .0001f);
        step();
        const auto delta = shots[0]->GetPosition() - last;
        CHECK(std::abs(delta.LengthSq() - .25f) < .0001f && std::abs(Vector3::Dot(delta, last)) < .0001f);
        CHECK(shots[1]->HasHit() && shots[1]->GetPosition() == impact);
        for (int i = 0; i < 6; ++i) step();
        CHECK(group.Empty() && ticks == 8 && shots[0]->GetElapsed() == 1.875f);
    }
    desc.lifeTime = 1;
    TestProjectile orphan(&app, desc);
    orphan.StartMotion(Vector3::UnitX, {.speed = 4}, nullptr, [](const FlightContext&) { return "Stop"; });
    {
        ProjectileGroup group(GroupBehavior({}, 4));
        group.Attach(0, orphan);
    }
    orphan.UpdateMotion(.25f);
    CHECK(orphan.GetPosition() == Vector3::UnitZ);

    TestProjectile expired(&app, desc);
    expired.StartMotion(Vector3::UnitX, {.speed = 1});
    expired.OnUpdate(1.f);
    expired.UpdateMotion(.1f);
    CHECK(!expired.GetActor()->GetComponent<toy::ColliderComponent>()->GetEnabled());
    expired.OnCollision().Emit({hurt});
    CHECK(expired.IsExpired() && !expired.HasHit() && expired.GetPosition() == Vector3::Zero);
}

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
    CHECK(bag->Add("Brick"));
    scene.ProcessPlayerInput({}, true);
    scene.Tick(0.f);
    CHECK(scene.reactions == 0 && scene.CurrentInteraction() && bag->Remove("Brick"));
    CHECK(scene.Phases().Current() == "Collect" && scene.CurrentInteraction());
    scene.ProcessPlayerInput({}, true);
    scene.Tick(0.f);
    CHECK(scene.Phases().Current() == "Done" && scene.reactions == 1 && bag->Count("Brick") == 1);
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
    press(toy::Button::A);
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
    press(toy::Button::A);
    CHECK(!details->IsOpen() && events.size() == 4 && events.back() == "details/use");
    bag.clear();
    CHECK(run->OpenMenu("details") && details->Entries().empty());
    press(toy::Button::B);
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
        for (int hz : {20, 60})
        {
            CheckSwordSwing(*this, hz, false);
            GetActorManager()->Finalize();
            CheckSwordSwing(*this, hz, true);
            GetActorManager()->Finalize();
        }
        CheckDodge(*this);
        GetActorManager()->Finalize();
        CheckMoveTo(*this);
        GetActorManager()->Finalize();
        for (int hz : {20, 60})
        {
            for (int index = 0; index < 6; ++index)
            {
                CheckBossCast(*this, index, hz);
                GetActorManager()->Finalize();
            }
        }
        CheckCastLab(*this);
        GetActorManager()->Finalize();
        CheckCombatHeal(*this);
        CheckAreaAttack(*this);
        CheckKiting(*this);
        GetActorManager()->Finalize();
        CheckReactions(*this);
        GetActorManager()->Finalize();
        CheckGuard(*this);
        GetActorManager()->Finalize();
        CheckGuardPreview(*this, false);
        GetActorManager()->Finalize();
        CheckGuardPreview(*this, true);
        GetActorManager()->Finalize();
        CheckDodgePreview(*this, false);
        GetActorManager()->Finalize();
        CheckDodgePreview(*this, true);
        GetActorManager()->Finalize();
        CheckMoveToGraph(*this);
        GetActorManager()->Finalize();
        CheckMoveToPreview(*this, "Noriko", false);
        GetActorManager()->Finalize();
        CheckMoveToPreview(*this, "Momotaro", true);
        GetActorManager()->Finalize();
        CheckMoveToPreview(*this, "SarukichiCompanion", false);
        GetActorManager()->Finalize();
        for (int hz : {20, 60})
        {
            CheckBossMelee(*this, "OniTaiji.Overhead", 5, hz);
            GetActorManager()->Finalize();
            CheckBossMelee(*this, "OniTaiji.Overhead", 5, hz, 2.f, .5f);
            GetActorManager()->Finalize();
            CheckBossMelee(*this, "OniTaiji.Overhead", 5, hz, 4.f, 1.f);
            GetActorManager()->Finalize();
            CheckBossMelee(*this, "OniTaiji.Overhead", 5, hz, 4.f, 0.f, true);
            GetActorManager()->Finalize();
            CheckBossMelee(*this, "OniTaiji.Sweep", 3, hz);
            GetActorManager()->Finalize();
            CheckBossMelee(*this, "OniTaiji.OverheadSmash", 4, hz);
            GetActorManager()->Finalize();
            for (float distance : {3.f, 6.f, 7.f})
            {
                CheckBossMelee(*this, "OniTaiji.LeapSmash", 8, hz, distance);
                GetActorManager()->Finalize();
            }
            CheckBossMelee(*this, "OniTaiji.LeapSmash", 8, hz, 7.f, 0.f, true);
            GetActorManager()->Finalize();
            CheckBossMelee(*this, "OniTaiji.FuryCombo", 6, hz);
            GetActorManager()->Finalize();
        }
        CheckAttackPatterns(*this);
        CheckLeapWarnings(*this);
        GetActorManager()->Finalize();
        CheckRoarPreview(*this, false);
        CheckRoarPreview(*this, true);
        CheckLeapPreview(*this, false);
        GetActorManager()->Finalize();
        CheckLeapPreview(*this, true);
        GetActorManager()->Finalize();
        CheckMeleePreview(*this);
        GetActorManager()->Finalize();
        CheckWindowMelee(*this);
        GetActorManager()->Finalize();
        CheckPlayerCombat(*this);
        GetActorManager()->Finalize();
        CheckPlayerSkills(*this);
        GetActorManager()->Finalize();
        CheckPlayerDesigner(*this, false);
        GetActorManager()->Finalize();
        CheckPlayerDesigner(*this, true);
        GetActorManager()->Finalize();
        CheckStatusTraits(*this);
        GetActorManager()->Finalize();
        CheckSceneCombatUpdates(*this);
        GetActorManager()->Finalize();
        CheckFighters(*this);
        GetActorManager()->Finalize();
        CheckCombatPresets(*this);
        GetActorManager()->Finalize();
        CheckRuntimeNPC(*this);
        GetActorManager()->Finalize();
        GetActorManager()->Finalize();
        CheckSkyAndWeather(*this);
        CheckFootPlane(*this);
        CheckSimpleShadow(*this);
        CheckOcean(*this);
        CheckObjectRendering(*this);
        CheckFieldBoundary(*this);
        CheckCharacterLights(*this);
        CheckLocalLights(*this);
        CheckProjectile(*this);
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
    void UpdateGame(float dt) override
    {
        if (frame == 0)
        {
            auto& environment = room.EnsureEnvironment();
            environment.Runtime().Settings().particles = {{.type = "Snow"}};
            environment.ApplyParticleSettings();
            environment.Runtime().RestartParticles();
            GetEnvironmentSystem()->SetWeather(toy::WeatherType::RAIN);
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
