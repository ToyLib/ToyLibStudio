#include "KitItem/ItemJson.h"
#include "KitCore/FlowProject.h"
#include "KitCharacter/Behavior/StateGraphJson.h"
#include "KitUI/HUD/HudJson.h"
#include "KitScene/EnvironmentDocument.h"
#include "KitScene/SceneAudioDocument.h"
#include "../../Game/ProjectData.h"
#include "Render/RenderQueue.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "Graphics/Light/PointLightComponent.h"
#include "DesignerFixture.h"
#include "../../ToyKitGear/src/GearEditor/Layout/LayoutDraft.h"
#include "RelayDelivery.h"
#include "TestSupport.h"
#include "ToyKit.h"
#include "KitCharacter/Actions/AttackAction.h"
#include "KitGameplay/MovementUtil.h"
#include "../../ToyKit/src/KitCharacter/Actions/GroundPath.h"
#include "ToyLib.h"
#include "Utils/JsonHelper.h"
#include "../../ToyKitGear/Apps/CharacterDesigner/Project.h"
#include "../../ToyKitGear/Apps/CharacterDesigner/ParametersPanel.h"
#include "../../ToyKitGear/Apps/CharacterDesigner/RuntimePreview.h"
#include "../../Game/OniTaiji/src/Field/FieldScene.h"
#include "KitCharacter/Combat/Health.h"
#include "../../Game/StarRelay/Scenes/RunScene.h"
#include "../../Game/StarRelay/Scenes/SceneChecks.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <iostream>
#include <limits>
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

CharacterDesc Open(const Project& project, const std::string& id)
{
    const auto entries = ListCharacters(project.Paths());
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
        auto data = Open(project, field ? "Master" : "Guide");
        data.id = name;
        auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData(project.game), data);
        BehaviorDraft edits;
        auto id = edits.Copy(project.Paths(), "TrialPreset_Move", resolver, "ToyKit.Preset.Wander");
        auto& source = *edits.scripts.at(id).draftSource;
        source.insert(source.find("self.goal = nil"), "self.project = '" + game +
                      "'\n    self.radius = ctx:param('radius')\n    ");
        rt::StateGraph draft{name, "Wait",
            {{"Wait", "ToyKit.Preset.Idle", {}, {}, "Lua"},
             {"Move", id, {}, {{"radius", radius}}, "Lua"}}, {}};
        edits.Save(project.Paths(), project.CurrentEvents(), data, draft, {}, {}, project.Characters());
    }
    const auto data = Open(project, name);
    CHECK(data.stateGraph == name);
    const auto graph = rt::ReadDefinition(project.game / "KitGear/StateGraphs/TrialPreset.json");
    const auto registry = rt::CharacterResolver::ForProject(game_entry::ProjectData(project.game), data).registry;
    CHECK(!registry.offline && registry.behaviors.at("ToyKit.Preset.Idle").preset);
    CHECK(!registry.behaviors.contains(field ? "StarRelay.TrialPreset_Move" : "OniTaiji.TrialPreset_Move"));
    CHECK(graph.states.at(1).behavior == game + ".TrialPreset_Move");
    CHECK(graph.states.at(1).parameters.at("radius") == radius);
    RuntimePreview preview(app, project, data, graph, Open(project, field ? "Momotaro" : "Toby"), Vector3(8,0,0));
    preview.Update(.016f);
    CHECK(preview.lastAction.find("ToyKit.Idle") != std::string::npos);
    preview.Request(rt::Operation::Change, "Move");
    preview.Update(.016f);
    CHECK(preview.Machine().Current() == "Move");
    const auto fields = preview.InspectSelf();
    CHECK(std::ranges::find(fields, "project = " + game) != fields.end());
    CHECK(std::ranges::find(fields, "radius = " + std::to_string(radius)) != fields.end());
}

toy::ColliderComponent* AttackCollider(Character& body)
{
    toy::ColliderComponent* attack = nullptr;
    for (auto* collider : body.GetBodyCollider()->GetOwner()->GetAllComponents<toy::ColliderComponent>())
    {
        if (collider->HasFlag(toy::C_HITBOX))
        {
            CHECK(!attack);
            attack = collider;
        }
    }
    return attack;
}

auto Bounds(const toy::ColliderComponent& collider)
{
    const auto box = collider.GetBoundingVolume()->GetAABB();
    return std::array{box->min.x, box->min.y, box->min.z, box->max.x, box->max.y, box->max.z};
}

// 接触は物理判定後と同じ通知を使い、実際に生成された攻撃判定から値を渡す。
void CheckMeleeRoute(toy::Application& app, const CharacterDesc& player, const CharacterDesc& enemy, int hp)
{
    auto registry = [&](const CharacterDesc& data) {
        return rt::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(*app.GetAssetManager()), data);
    };
    rt::CharacterRuntime hero(&app, ResolveCharacter(registry(player), player), {}, nullptr);
    rt::CharacterRuntime first(&app, ResolveCharacter(registry(enemy), enemy), {}, nullptr);
    rt::CharacterRuntime second(&app, ResolveCharacter(registry(enemy), enemy), {}, nullptr);
    auto& attacker = hero.GetBody();
    auto& target = first.GetBody();
    auto& other = second.GetBody();
    attacker.SetAttackColliderActive(true);
    auto* attack = AttackCollider(attacker);
    CHECK(attack && attack->GetEnabled() && attack->HasFlag(toy::C_PLAYER_TEAM));
    CHECK(attack->GetHitParameters() == player.combat->hitParameters);
    CHECK(attack->GetKnockback().distance == 2.5f);
    CHECK(target.GetBodyCollider()->HasFlag(toy::C_ENEMY_TEAM));
    int received = 0;
    int confirmed = 0;
    EventBus bus;
    std::vector<std::string> events;
    std::vector<Connection> slots;
    for (const auto name : {"Character.Damaged", "Status.HPChanged", "Character.Died", "Attack.Hit"})
        slots.push_back(bus.ConnectSlot(name, [&](const Event& event) {
            events.push_back(event.name);
            if (event.name == "Attack.Hit")
            {
                CHECK(event.source.definitionId == player.id && event.source.instanceId == attacker.GetTargetHandle().InstanceId());
                CHECK(std::get<int64_t>(event.payload.at("amount")) == 19);
            }
        }));
    target.OnDamaged().Connect([&](const DamageEvent& hit) {
        toy::kit::detail::EmitDamageEvents(bus, target, "Enemy", hit);
    });
    target.OnAttackReceived().Connect([&](const AttackReceivedEvent& hit) {
        ++received;
        if (received == 1)
        {
            CHECK(hit.attacker == attacker.GetBodyCollider()->GetOwner() && hit.parameters == player.combat->hitParameters);
        }
    });
    attacker.OnAttackHit().Connect([&](const AttackHitEvent& hit) {
        ++confirmed;
        CHECK(hit.target == target.GetBodyCollider()->GetOwner() && hit.damage == 19 && hit.remainingHp == hp - 19);
    });
    const auto initial = second.Machine().Current();
    CHECK(first.Machine().Current() == initial);
    target.OnCollision().Emit({attack, target.Hurtboxes().front()});
    target.OnCollision().Emit({attack, target.Hurtboxes().front()});
    CHECK(received == 1 && confirmed == (hp ? 1 : 0));
    if (hp)
    {
        CHECK(target.GetStatus()->hp == hp - 19);
        target.ReceiveHit({{"damage", hp}});
        CHECK(target.IsDefeated() && first.Machine().Current() == "Dead");
        CHECK(!target.IsAttackColliderActive() && other.GetStatus()->hp == hp);
    }
    else
    {
        CHECK(!target.GetStatus() && !target.IsDefeated() && first.Machine().Current() == initial);
    }
    CHECK(!other.IsDefeated() && second.Machine().Current() == initial);
    CHECK(events.empty());
    bus.Dispatch();
    if (hp) CHECK((events == std::vector<std::string>{"Character.Damaged", "Status.HPChanged", "Attack.Hit",
                                                     "Character.Damaged", "Status.HPChanged", "Character.Died"}));
    else CHECK(events.empty());
}

void CheckBossDecisions(toy::Application& app)
{
    const auto data = Open(oni, "Rasetsumaru");
    auto hero = MakeCharacterCreateInfo(Open(oni, "Momotaro"));
    hero.colliderFlags = toy::C_PLAYER_TEAM | toy::C_BODY;
    hero.useGravity = false;
    Character player(&app, hero);
    player.SetPosition(Vector3(0, 0, 8));
    auto resolver = rt::CharacterResolver::ForRuntime(DefinitionPaths(*app.GetAssetManager()), data);
    rt::CharacterRuntime enemy(&app, ResolveCharacter(resolver, data), {}, &player);
    auto& body = enemy.GetBody();
    body.GetActorHandle().Resolve()->GetComponent<toy::GravityComponent>()->SetTickEnabled(false);
    enemy.Request({rt::Operation::Change, "Battle"});
    std::vector<int> attacks;
    bool attacking{};
    int rest{};
    for (int i = 0; i < 600 && attacks.size() < 2; ++i)
    {
        enemy.Update(1.f / 60.f);
        app.GetActorManager()->Update(1.f / 60.f, false);
        if (body.IsAttacking() && !attacking)
        {
            attacks.push_back(body.MotionPlayer()->CurrentClip());
            CHECK(body.GetPosition().z >= 3.99f);
        }
        if (attacks.size() == 1 && !body.IsAttacking())
        {
            ++rest;
        }
        attacking = body.IsAttacking();
    }
    CHECK(attacks.size() == 2 && attacks[0] == 3 && attacks[1] == 4 && rest >= 82 && rest <= 88);
    const int maxHp = body.GetStatus()->maxHp;
    CHECK(maxHp == 520);
    const int phaseDamage = maxHp * 2 / 5;
    body.ReceiveHit({{"damage", phaseDamage}});
    CHECK(body.GetStatus()->hp == maxHp);
    for (int i = 0; i < 300 && body.IsAttacking(); ++i)
    {
        enemy.Update(1.f / 60.f);
        app.GetActorManager()->Update(1.f / 60.f, false);
    }
    CHECK(!body.IsAttacking());
    body.ReceiveHit({{"damage", phaseDamage}});
    CHECK(body.GetStatus()->hp == maxHp - phaseDamage);
    int afterRoar{}, afterCombo{};
    for (int i = 0; i < 1800 && attacks.size() < 6; ++i)
    {
        enemy.Update(1.f / 60.f);
        app.GetActorManager()->Update(1.f / 60.f, false);
        if (body.IsAttacking() && !attacking)
        {
            attacks.push_back(body.MotionPlayer()->CurrentClip());
        }
        if (body.IsAttacking() && body.MotionPlayer()->CurrentClip() == 5)
        {
            CHECK(!body.IsAttackColliderActive());
        }
        if (!body.IsAttacking() && attacks.size() == 3)
        {
            ++afterRoar;
        }
        if (!body.IsAttacking() && attacks.size() == 4)
        {
            ++afterCombo;
        }
        if (attacks.size() == 5 && !body.IsAttacking())
        {
            player.SetPosition(body.GetPosition() + Vector3(0, 0, 6));
        }
        attacking = body.IsAttacking();
    }
    CHECK(attacks == std::vector<int>({3, 4, 5, 6, 3, 8}));
    CHECK(afterRoar >= 61 && afterRoar <= 67);
    CHECK(afterCombo >= 109 && afterCombo <= 115);
    CHECK(player.GetInt("OniTaiji.LeapTarget") == 1);
    const auto takeoff = body.GetPosition();
    player.SetPosition(takeoff + Vector3(6, 0, 0));
    for (int i = 0; i < 300 && player.GetInt("OniTaiji.LeapTarget") == 1; ++i)
    {
        enemy.Update(1.f / 60.f);
        app.GetActorManager()->Update(1.f / 60.f, false);
    }
    enemy.Update(1.f / 60.f);
    CHECK(player.GetInt("OniTaiji.LeapTarget") == 0);
    const auto step = body.GetPosition() - takeoff;
    CHECK(std::abs(step.x) < .1f && step.z > 1.9f && step.z <= 3.01f);
    player.SetPosition(Vector3(0, 0, 50));
    for (int i = 0; i < 200; ++i)
    {
        enemy.Update(1.f / 60.f);
        app.GetActorManager()->Update(1.f / 60.f, false);
    }
    CHECK(!body.IsAttackColliderActive() && enemy.Machine().Current() != "Battle");
}

void CheckSarukichi(toy::Application& app)
{
    const auto data = Open(oni, "Sarukichi");
    auto hero = MakeCharacterCreateInfo(Open(oni, "Momotaro"));
    hero.colliderFlags = toy::C_PLAYER_TEAM | toy::C_BODY;
    hero.useGravity = false;
    Character player(&app, hero);
    player.SetPosition(Vector3(0, 0, 2.15f));
    auto resolver = rt::CharacterResolver::ForRuntime(DefinitionPaths(*app.GetAssetManager()), data);
    rt::CharacterRuntime enemy(&app, ResolveCharacter(resolver, data), {}, &player);
    auto& body = enemy.GetBody();
    body.GetActorHandle().Resolve()->GetComponent<toy::GravityComponent>()->SetTickEnabled(false);
    enemy.Request({rt::Operation::Change, "Battle"});
    int hits{};
    player.OnAttackReceived().Connect([&](const auto&) { ++hits; });
    auto tick = [&]
    {
        enemy.Update(1.f / 60.f);
        app.GetPhysWorld()->Step();
        app.GetActorManager()->Update(1.f / 60.f, false);
    };
    const auto attack = [&](int clip, float range, bool dodge)
    {
        player.SetPosition(body.GetPosition() + Vector3(0, 0, range));
        for (int i = 0; i < 240 && !body.IsAttacking(); ++i)
        {
            tick();
        }
        CHECK(body.IsAttacking() && body.MotionPlayer()->CurrentClip() == clip);
        const int hp = body.GetStatus()->hp;
        // 棒を構えた時点から三連突きの各段の合間まで、被弾で技が途切れない。
        body.ReceiveHit({{"damage", 10}});
        CHECK(body.GetStatus()->hp == hp);
        hits = 0;
        int windows{};
        bool active{};
        for (int i = 0; i < 180 && body.IsAttacking(); ++i)
        {
            tick();
            if (body.IsAttackColliderActive() && !active)
            {
                ++windows;
            }
            if (body.IsAttacking() && active != body.IsAttackColliderActive())
            {
                body.ReceiveHit({{"damage", 10000}});
                CHECK(body.GetStatus()->hp == hp);
            }
            active = body.IsAttackColliderActive();
            if (dodge && hits == 1)
            {
                player.SetPosition(body.GetPosition() + Vector3(4, 0, 0));
            }
        }
        CHECK(!active && !body.IsAttacking() && windows == (clip == 3 ? 3 : 1));
        return hits;
    };
    CHECK(attack(3, 2.15f, false) == 3);
    CHECK(attack(5, 2.15f, false) == 1);
    CHECK(attack(4, 1.65f, false) == 1);
    CHECK(attack(5, 1.65f, false) == 1);
    CHECK(attack(3, 2.15f, true) == 1);
    // 技の終了直後には通常の反撃も致命打も通る。
    const int hp = body.GetStatus()->hp;
    body.ReceiveHit({{"damage", 10}});
    CHECK(body.GetStatus()->hp == hp - 10);
    body.ReceiveHit({{"damage", 10000}});
    tick();
    CHECK(!body.IsAttackColliderActive() && body.IsDefeated());
}

void CheckBossCombat(toy::Application& app)
{
    const auto boss = Open(oni, "Rasetsumaru");
    auto desc = MakeEnemyCreateInfo(boss, EnemyTargeting::Fixed);
    desc.useGravity = false;
    Character oniBody(&app, desc);
    const Vector3 origin(100, 0, 100);
    oniBody.SetPosition(origin);
    CHECK(oniBody.Hurtboxes().size() == 15 && oniBody.Hitboxes().size() == 3);
    CHECK(!oniBody.GetBodyCollider()->HasFlag(toy::C_HURTBOX));
    const auto step = [&]
    {
        app.GetPhysWorld()->Step();
        app.GetActorManager()->Update(1.f / 60.f, false);
    };
    oniBody.PlayAnimation(boss.ResolveMotions().idle);
    step();
    step();
    const auto* head = oniBody.Hurtboxes().front();
    CHECK(head->GetCenterPosition().y > 5.f);
    CHECK(oniBody.Hurtboxes().back()->GetCenterPosition().y < 2.f);

    // 足元と頭に同じ攻撃を当て、ボーン位置とダメージ倍率を実際の物理判定で確認する。
    toy::Actor probe(&app);
    auto* blade = probe.CreateComponent<toy::ColliderComponent>();
    blade->SetFlags(toy::C_PLAYER_TEAM | toy::C_HITBOX);
    blade->SetIsTrigger(true);
    blade->SetHitParameters({{"damage", 5}});
    blade->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-.2f, -.2f, -.2f), Vector3(.2f, .2f, .2f));
    std::vector<int> hits;
    oniBody.OnAttackReceived().Connect([&](const AttackReceivedEvent& hit)
    {
        hits.push_back(hit.parameters.GetInt("damage").value());
    });
    const auto place = [&](Vector3 point)
    {
        probe.SetPosition(point);
        probe.ComputeWorldTransform();
        step();
    };
    place(oniBody.Hurtboxes().back()->GetCenterPosition());
    place(origin + Vector3(20, 0, 0));
    place(head->GetCenterPosition());
    CHECK(hits.size() == 2 && hits.front() == 5 && hits.back() == 10);
    blade->SetEnabled(false);

    // 前方の相手に横薙ぎが届き、連撃は区間ごとに判定が開閉する。
    auto hero = MakeCharacterCreateInfo(Open(oni, "Momotaro"));
    hero.colliderFlags = toy::C_PLAYER_TEAM | toy::C_BODY;
    hero.useGravity = false;
    Character player(&app, hero);
    player.SetRotation(Quaternion(Vector3::UnitY, Math::Pi));
    const auto* target = player.Hurtboxes().front();
    int notifications{};
    player.OnAttackReceived().Connect([&](const auto&)
    {
        ++notifications;
    });
    auto resolver = rt::CharacterResolver::ForRuntime(DefinitionPaths(*app.GetAssetManager()), boss);
    for (const auto& bind : resolver.registry.binders)
    {
        bind(resolver.registry, &app, oniBody, boss);
    }
    const auto& actions = resolver.registry.actions;
    for (const int clip : {3, 4, 6, 7, 8})
    {
        // 回転突進の金棒は高い位置を通る。ジャンプ中の桃太郎を外周に置く。
        player.SetPosition(origin + (clip == 7 ? Vector3(0, 2.4f, 6) : Vector3(0, 0, 4)));
        player.GetWorldTransform();
        notifications = 0;
        std::unique_ptr<rt::ActionInstance> action;
        if (clip == 3 || clip == 4 || clip == 6)
        {
            const auto id = clip == 3 ? "OniTaiji.Sweep" : clip == 4 ? "OniTaiji.OverheadSmash" : "OniTaiji.FuryCombo";
            action = actions.at(id).create();
            CHECK(!action->TryStart(oniBody, {}));
            CHECK(action->TryStart(oniBody, {.target = &player}));
            CHECK(oniBody.MotionPlayer()->CurrentClip() == clip);
        }
        else
        {
            CHECK(oniBody.PlayAttack(clip, 0, {.hitStart = .2f, .hitEnd = .8f}));
        }
        int intervals{};
        bool previous{};
        bool reached{};
        for (int i = 0; i < 240 && oniBody.IsAttacking(); ++i)
        {
            step();
            const auto* club = oniBody.Hitboxes().front();
            const bool active = club->GetEnabled();
            if (active && !previous)
            {
                ++intervals;
            }
            previous = active;
            reached |= std::ranges::any_of(target->Contacts(), [club](const auto& contact)
            {
                return contact.Resolve() == club;
            });
        }
        if (action)
        {
            CHECK(action->Update(oniBody, 0.f) == rt::ActionStatus::Completed);
            action->Finish(oniBody, {.status = rt::ActionStatus::Completed});
        }
        CHECK(!oniBody.IsAttackColliderActive() && intervals == (clip == 6 ? 3 : 1));
        CHECK(reached && notifications >= 1 && notifications <= intervals);
        if (clip == 6)
        {
            CHECK(notifications >= 2);
        }
    }
    auto cancel = actions.at("OniTaiji.Sweep").create();
    CHECK(cancel->TryStart(oniBody, {.target = &player}));
    for (int i = 0; i < 120 && !oniBody.IsAttackColliderActive(); ++i)
    {
        step();
    }
    CHECK(oniBody.IsAttackColliderActive());
    cancel->Finish(oniBody, {.status = rt::ActionStatus::Cancelled});
    CHECK(!oniBody.IsAttackColliderActive() && oniBody.IsMovable());

    // 狙っていた仲間が退場したら跳び込みを中断し、桃太郎を選び直せる。
    auto leap = actions.at("OniTaiji.LeapSmash").create();
    {
        Character companion(&app, hero);
        companion.SetPosition(origin + Vector3(0, 0, 6));
        CHECK(leap->TryStart(oniBody, {.target = &companion}));
        CHECK(companion.GetInt("OniTaiji.LeapTarget") == 1);
    }
    CHECK(leap->Update(oniBody, .01f) == rt::ActionStatus::Cancelled);
    leap->Finish(oniBody, {.status = rt::ActionStatus::Cancelled});
    CHECK(leap->TryStart(oniBody, {.target = &player}));
    leap->Finish(oniBody, {.status = rt::ActionStatus::Cancelled});
    CHECK(player.GetInt("OniTaiji.LeapTarget") == 0 && !oniBody.IsAttackColliderActive());

    // 壁際で旋回しても、腕や武器のトリガーは本体を押し戻さない。
    toy::Actor wall(&app);
    auto* obstacle = wall.CreateComponent<toy::ColliderComponent>();
    obstacle->SetFlags(toy::C_WALL);
    obstacle->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-.1f, 0, -10), Vector3(.1f, 12, 10));
    wall.SetPosition(origin + Vector3(2.5f, 0, 0));
    wall.ComputeWorldTransform();
    player.SetCollisionEnabled(false);
    bool touched{};
    for (int i = 0; i < 12; ++i)
    {
        oniBody.SetRotation(Quaternion(Vector3::UnitY, i * Math::Pi / 6.f));
        oniBody.GetWorldTransform();
        step();
        touched |= !obstacle->Contacts().empty();
        CHECK((oniBody.GetPosition() - origin).LengthSq() < .0001f);
    }
    CHECK(touched);
}

void CheckMultipleContacts(toy::Application& app, CharacterDesc enemy)
{
    enemy.hurtboxes.push_back({.id = "weak", .damageMultiplier = 2.f});
    enemy.combat->hitboxes.push_back({.id = "second"});
    enemy.combat->hitParameters = {{"damage", 5}, {"fire", 3}};
    auto info = MakeEnemyCreateInfo(enemy, EnemyTargeting::Fixed);
    Character target(&app, info);
    info.colliderFlags = toy::C_PLAYER_TEAM | toy::C_BODY;
    Character attacker(&app, info);
    attacker.SetAttackColliderActive(true);
    const auto hurt = target.Hurtboxes();
    const auto attack = attacker.Hitboxes();
    CHECK(hurt.size() == 2 && attack.size() == 2);
    std::vector<int> damage;
    target.OnAttackReceived().Connect([&](const AttackReceivedEvent& hit)
    {
        CHECK(hit.parameters.GetInt("fire") == 3);
        damage.push_back(hit.parameters.GetInt("damage").value());
    });
    // 通常部位の通知が先でも、同じ区間に別の攻撃箱が触れた弱点を採用する。
    attack[0]->Collided(hurt[0]);
    attack[1]->Collided(hurt[1]);
    target.OnCollision().Emit({attack[0], hurt[0]});
    target.OnCollision().Emit({attack[1], hurt[1]});
    CHECK(damage == std::vector<int>{10});
    attack[1]->ClearContacts();
    target.OnCollision().Emit({attack[0], hurt[0]});
    CHECK(damage.size() == 1);
    attacker.SetAttackColliderActive(false);
    attacker.SetAttackColliderActive(true);
    target.OnCollision().Emit({attack[0], hurt[0]});
    CHECK(damage.size() == 2 && damage.back() == 5);

    ProjectileCreateInfo shot;
    shot.colliderFlags = toy::C_PLAYER_TEAM | toy::C_HITBOX;
    shot.colliderHalfSize = .5f;
    shot.hitParameters = info.hitParameters;
    Projectile projectile(&app, shot);
    projectile.SetCollisionEnabled(true);
    auto* bullet = projectile.GetActorHandle().Resolve()->GetComponent<toy::ColliderComponent>();
    bullet->Collided(hurt[0]);
    bullet->Collided(hurt[1]);
    projectile.OnCollision().Emit({hurt[0], bullet});
    CHECK(damage.size() == 3 && damage.back() == 10);
}

void CheckPreviewRoute(toy::Application& app, CharacterDesc hero, const CharacterDesc& enemy)
{
    hero.player->lockOn = false;
    hero.sceneSlots = {{{"Attack.Hit", {{"amount", 19}}}, {SourceKind::Self}}};
    const auto before = hero;
    rt::StateGraph graph{hero.stateGraph, "Waiting",
        {{"Waiting", "ToyKit.Inactive", {}, {}, "C++"}, {"Confirmed", "ToyKit.Inactive", {}, {}, "C++"}},
        {{"Waiting", "Confirmed", "Attack.Hit", rt::Operation::Change, rt::TransitionTrigger::Event}}};
    RuntimePreview preview(app, oni, hero, graph, enemy, Vector3(0, 0, 2));
    auto& target = preview.TargetBody();
    CHECK(!hero.ResolveLockOn() && target.GetBodyCollider()->HasFlag(toy::C_BODY));
    CHECK(target.GetBodyCollider()->HasFlag(toy::C_ENEMY_TEAM) && !AttackCollider(target));
    auto& body = preview.Body();
    body.SetAttackColliderActive(true);
    auto* attack = AttackCollider(body);
    CHECK(attack && target.GetStatus()->hp == 73);
    target.OnCollision().Emit({attack, target.Hurtboxes().front()});
    CHECK(target.GetStatus()->hp == 54);
    preview.Update(.016f);
    preview.Update(.016f);
    CHECK(preview.Machine().Current() == "Confirmed");
    CHECK(hero == before && !enemy.parameters.GetInt("hp"));
}

// 役割・近接攻撃・操作設定の全組み合わせを、同じモデルと初期状態で比較する。
void CheckRoleRoute(toy::Application& app, bool writing, CharacterRole role, bool melee, bool controls)
{
    const Project project{"RoleChecks"};
    const bool player = role == CharacterRole::Player;
    const bool fighter = role == CharacterRole::Enemy || role == CharacterRole::Companion;
    const bool valid = player || (!controls && melee == fighter);
    const rt::StateGraph graph{"Probe", "Ready", {{"Ready", "ToyKit.Inactive", {}, {}}}, {}};

    CharacterDesc direct;
    direct.id = std::string("Probe") + RoleNames[static_cast<int>(role)] + (melee ? "Armed" : "Peaceful") +
                (controls ? "Custom" : "Default");
    direct.model = "ToyKit/Models/Hero/hero_f.gltf";
    direct.parameters = {{"score", 42}};
    direct.motions.idle = 17;
    direct.motions.flee = 11;
    direct.motions.chase = 11;
    if (role != CharacterRole::None)
    {
        direct.stateGraph = graph.id;
    }
    auto edited = direct;
    edited.role = role == CharacterRole::NPC ? CharacterRole::Player : CharacterRole::NPC;
    if (edited.role == CharacterRole::Player)
    {
        edited.player.emplace();
    }
    parameters::ChangeRole(edited, role);
    parameters::SetMelee(edited, melee);
    direct.role = role;
    const bool useAgent = role == CharacterRole::NPC || fighter;
    if (useAgent)
    {
        direct.turnSpeedDegPerSec = 315.f;
        edited.turnSpeedDegPerSec = direct.turnSpeedDegPerSec;
    }
    if (melee)
    {
        direct.combat.emplace();
    }
    if (controls)
    {
        auto& settings = direct.player.emplace();
        settings.lockOn = !melee;
        direct.motions.jump = edited.motions.jump = 0;
        if (player)
        {
            edited.player = settings;
        }
    }

    auto input = nlohmann::json::parse(CharacterJson(edited));
    if (melee)
    {
        input["combat"] = nlohmann::json::object();
    }
    else
    {
        input.erase("combat");
    }
    if (controls)
    {
        input["player"] = {{"lockOn", {{"enabled", !melee}}}};
    }
    auto rejection = [](auto action) -> std::string {
        try
        {
            action();
        }
        catch (const std::invalid_argument& error)
        {
            return error.what();
        }
        return {};
    };
    if (!valid)
    {
        const auto error = rejection([&] { MakeCharacterCreateInfo(direct); });
        CHECK(!error.empty());
        CHECK(rejection([&] { ParseCharacter(input.dump()); }) == error);
        CHECK(rejection([&] { SaveCharacter(project.Paths(), project.Characters(), direct); }) == error);
        CHECK(!fs::exists(project.Characters() / (direct.id + ".json")));
        const auto registry = rt::CharacterResolver::ForProject(game_entry::ProjectData(oni.game), direct).registry;
        CHECK(rejection([&] { ValidateCharacterGraph(registry, direct, graph); }) == error);
        CHECK(!edited.player && edited.combat.has_value() == fighter);
        return;
    }

    if (writing)
    {
        SaveCharacter(project.Paths(), project.Characters(), edited);
    }
    const auto json = ParseCharacter(input.dump());
    const auto saved = Open(project, direct.id);
    for (const auto* data : {static_cast<const CharacterDesc*>(&direct), &json, &saved})
    {
        CHECK(*data == direct);
        auto resolver = rt::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(*app.GetAssetManager()), *data);
        if (role == CharacterRole::None)
        {
            CHECK(rejection([&] { rt::CharacterRuntime actor(&app, ResolveCharacter(resolver, *data, &graph), {}, nullptr); })
                  == "Character runtime requires a role");
            continue;
        }
        const bool lockOn = player && (controls ? !melee : melee);
        CHECK(data->ResolveLockOn() == lockOn);
        auto check = [&](Character& body, const auto& machine) {
            CHECK(machine.Current() == "Ready" && body.GetInt("score") == 42);
            CHECK(!body.GetStatus() && !body.IsDefeated() && !body.IsAttackColliderActive());
            CHECK((AttackCollider(body) != nullptr) == melee);
            auto* owner = body.GetBodyCollider()->GetOwner();
            CHECK((body.GetAgentMove() != nullptr) == useAgent);
            CHECK(body.GetTurnSpeedDegPerSec() == (useAgent ? 315.f : 0.f));
            CHECK((owner->GetComponent<toy::DirMoveComponent>() != nullptr) == player);
            CHECK((owner->GetComponent<toy::OrbitCameraComponent>() != nullptr) == player);
            CHECK((owner->GetComponent<toy::SensorComponent>() != nullptr) == (!player || lockOn));
        };
        {
            rt::CharacterRuntime actor(&app, ResolveCharacter(resolver, *data, &graph), {}, nullptr);
            check(actor.GetBody(), actor.Machine());
        }
        RuntimePreview preview(app, oni, *data, graph, *data, Vector3(0, 0, 3));
        check(preview.Body(), preview.Machine());
    }
}

void CheckGroundFollow(toy::Application& app, int hz, const std::string& id, bool trail, bool pair = false)
{
    const float dt = 1.f / hz;
    toy::Actor floor(&app), pillar(&app);
    auto* ground = floor.CreateComponent<toy::ColliderComponent>();
    ground->SetFlags(toy::C_GROUND);
    ground->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-30, -1, -30), Vector3(30, 0, 30));
    floor.ComputeWorldTransform();
    auto resolve = [&](const std::string& name)
    {
        auto data = Open(oni, name);
        auto resolver = rt::CharacterResolver::ForRuntime(DefinitionPaths(*app.GetAssetManager()), data);
        return ResolveCharacter(resolver, data);
    };
    rt::CharacterRuntime hero(&app, resolve("Momotaro"), {}, nullptr);
    auto& leader = hero.GetBody();
    rt::CharacterRuntime ally(&app, resolve(id), {}, &leader);
    auto& body = ally.GetBody();
    std::unique_ptr<rt::CharacterRuntime> rear;
    if (pair)
    {
        rear = std::make_unique<rt::CharacterRuntime>(&app, resolve("SarukichiCompanion"), AgentPlacement{}, &leader);
        rear->GetBody().SetPosition(Vector3(0, 0, -4));
    }
    uint64_t maxSamples{};
    double peakUs{};
    auto tick = [&]
    {
        const auto before = app.GetPhysWorld()->Stats().ground;
        const auto started = std::chrono::steady_clock::now();
        ally.Update(dt);
        const auto elapsed = std::chrono::steady_clock::now() - started;
        peakUs = std::max(peakUs, std::chrono::duration<double, std::micro>(elapsed).count());
        maxSamples = std::max(maxSamples, app.GetPhysWorld()->Stats().ground - before);
        if (rear)
        {
            rear->Update(dt);
        }
        app.GetActorManager()->Update(dt, false);
        app.GetPhysWorld()->Step();
        CHECK(ally.Machine().Current() == "Follow" && ally.GetBehavior()->Diagnostic().empty());
    };
    if (pair)
    {
        toy::Actor left(&app), right(&app);
        if (trail)
        {
            for (auto* edge : {&left, &right})
            {
                auto* side = edge->CreateComponent<toy::ColliderComponent>();
                side->SetFlags(toy::C_WALL);
                side->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-1, 0, -20), Vector3(1, 6, 20));
                edge->SetPosition(Vector3(edge == &left ? -3.8f : 3.8f, 0, 0));
                edge->ComputeWorldTransform();
            }
        }
        for (int i = 0; i < 4 * hz; ++i)
        {
            leader.SetPosition(Vector3(0, 0, 6.f + std::min(12.f, 6.f * i * dt)));
            tick();
        }
        const auto front = body.GetPosition();
        const auto back = rear->GetBody().GetPosition();
        std::cout << "Pair narrow=" << trail << " front=" << front.x << "," << front.z
                  << " back=" << back.x << "," << back.z << std::endl;
        CHECK(front.z > 10 && back.z > 7);
        if (trail)
        {
            const auto frontBox = body.GetBodyCollider()->GetBoundingVolume()->GetOBB();
            const auto backBox = rear->GetBody().GetBodyCollider()->GetBoundingVolume()->GetOBB();
            CHECK(frontBox && backBox);
            CHECK(front.z - back.z >= frontBox->radius.z + backBox->radius.z && front.z <= 13.1f);
            CHECK(std::abs(front.x) < .5f && std::abs(back.x) < .5f);
        }
        else
        {
            CHECK(front.x < -1 && back.x > 1);
        }
        return;
    }
    leader.SetPosition(Vector3(0, 0, 6));
    for (int i = 0; i < hz; ++i)
    {
        tick();
    }
    leader.SetPosition(Vector3(0, 0, 7.5f));
    tick();
    const float before = body.GetPosition().z;
    leader.SetPosition(Vector3(0, 0, 10));
    for (int i = 0; i < hz; ++i)
    {
        tick();
    }
    const float stop = GetDistanceXZ(body, leader.GetPosition());
    CHECK(std::abs(before) < .01f && std::abs(stop - 5.f) < .02f);
    const auto resting = body.GetPosition();
    std::cout << "Ground flat samples=" << maxSamples << " peakUs=" << peakUs << std::endl;
    CHECK(maxSamples < 150);
    CHECK(id == "InumaruCompanion" ? resting.x < -1.f : resting.x > 1.f);
    for (int i = 0; i < hz / 2; ++i)
    {
        leader.SetPosition(Vector3(0, 0, 11.f + .2f * (i % 2)));
        tick();
        CHECK(GetDistanceXZ(body, resting) < .02f);
    }
    body.SetPosition(Vector3(0, resting.y, 5));
    body.GetActorHandle().Resolve()->ComputeWorldTransform();
    const rt::GroundPath path(body);
    const auto start = rt::GroundPath::Position(body);
    CHECK(path.Connects(start, start + Vector3(0, 0, 12)));
    CHECK(!path.Connects(start, start + Vector3(0, 4, 2)));
    CHECK(!path.Connects(start, start + Vector3(0, 0, 28)));
    auto& terrain = app.GetPhysWorld()->Terrain();
    CHECK(terrain.PolygonCount() == 0);
    for (float slope : {.75f, 1.5f})
    {
        const float top = 10.f * slope;
        terrain.SetPolygons({
            {Vector3(-10, 0, 5), Vector3(-10, top, 15), Vector3(10, 0, 5)},
            {Vector3(10, 0, 5), Vector3(-10, top, 15), Vector3(10, top, 15)}
        });
        CHECK(path.Connects(start, start + Vector3(0, slope * 6.f, 6)) == (slope < 1.f));
    }
    terrain.SetPolygons({});
    if (id == "InumaruCompanion" && !trail)
    {
        // キャラクターの縮尺に合わせ、体幅より広い隙間と狭い隙間を作る。
        const auto box = body.GetBodyCollider()->GetBoundingVolume()->GetOBB();
        CHECK(box);
        const float radius = std::max(box->radius.x, box->radius.z);
        const float wide = 18.f + radius + 1.f;
        const float narrow = 18.f + radius * .8f;
        toy::Actor left(&app), right(&app);
        for (auto* edge : {&left, &right})
        {
            auto* side = edge->CreateComponent<toy::ColliderComponent>();
            side->SetFlags(toy::C_WALL);
            side->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-18, 0, -1), Vector3(18, 6, 1));
            edge->SetPosition(Vector3(edge == &left ? -wide : wide, 0, 10));
            edge->ComputeWorldTransform();
        }
        CHECK(path.Connects(start, start + Vector3(0, 0, 12)));
        for (auto* edge : {&left, &right})
        {
            edge->SetPosition(Vector3(edge == &left ? -narrow : narrow, 0, 10));
            edge->ComputeWorldTransform();
        }
        CHECK(!path.Connects(start, start + Vector3(0, 0, 12)));
        leader.SetPosition(Vector3(0, 0, 17));
        for (int i = 0; i < hz; ++i)
        {
            tick();
            CHECK(body.GetPosition().z < 9.f);
        }
    }
    auto* wall = pillar.CreateComponent<toy::ColliderComponent>();
    wall->SetFlags(toy::C_WALL);
    wall->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-1, 0, -1), Vector3(1, 6, 1));
    pillar.SetPosition(Vector3(0, 0, 10));
    pillar.ComputeWorldTransform();
    CHECK(!path.Connects(start, start + Vector3(0, 0, 12)));
    CHECK(path.Connects(start, start + Vector3(6, 0, 0)));
    if (trail)
    {
        // リーダーの通過点を使い、柱の左側から追いつく。
        for (int i = 0; i <= hz * 2; ++i)
        {
            leader.SetPosition(Vector3(-6, 0, 5.f + 6.f * i * dt));
            tick();
        }
        for (int i = 0; i <= hz; ++i)
        {
            leader.SetPosition(Vector3(-6.f + 6.f * i * dt, 0, 17));
            tick();
        }
    }
    leader.SetPosition(Vector3(0, 0, 17));
    int stalled{}, longest{}, frames{};
    peakUs = 0;
    maxSamples = 0;
    for (int i = 0; i < 3 * hz; ++i)
    {
        const auto prev = body.GetPosition();
        tick();
        ++frames;
        stalled = GetDistanceXZ(body, prev) < .001f ? stalled + 1 : 0;
        longest = std::max(longest, stalled);
        if (GetDistanceXZ(body, leader.GetPosition()) <= (trail ? 7.51f : 5.05f))
        {
            break;
        }
    }
    std::cout << "Ground follow " << id << " trail=" << trail << " Hz=" << hz << " before=" << before << " stop=" << stop
              << " pillar=" << GetDistanceXZ(body, leader.GetPosition()) << " stall=" << longest * dt
              << " catch=" << frames * dt << " samples=" << maxSamples << " peakUs=" << peakUs << std::endl;
    CHECK(GetDistanceXZ(body, leader.GetPosition()) <= (trail ? 7.51f : 5.05f));
    if (!trail)
    {
        // 壁の裏で水平距離だけ近くても、待機せず角を回って合流する。
        body.SetPosition(Vector3(0, resting.y, 6));
        leader.SetPosition(Vector3(0, 0, 13));
        toy::Actor corner(&app);
        auto* arm = corner.CreateComponent<toy::ColliderComponent>();
        arm->SetFlags(toy::C_WALL);
        arm->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-5, 0, -1), Vector3(0, 6, 1));
        corner.SetPosition(Vector3(0, 0, 10));
        corner.ComputeWorldTransform();
        for (int i = 0; i < 3 * hz; ++i)
        {
            tick();
        }
        std::cout << "Corner x=" << body.GetPosition().x << " z=" << body.GetPosition().z
                  << " gap=" << GetDistanceXZ(body, leader.GetPosition()) << std::endl;
        CHECK(body.GetPosition().x > 2.f);
        CHECK(GetDistanceXZ(body, leader.GetPosition()) >= 4.9f);
        CHECK(GetDistanceXZ(body, leader.GetPosition()) <= 7.5f);
        CHECK(path.Connects(rt::GroundPath::Position(body), rt::GroundPath::Position(leader), true));
    }
}

enum class FollowTrial { RaisedLeader, Ledge, Terrain, Glide, Hover, Rise, Land, Forced, Regroup, Blocked, Steep };

// 停止と再出発、斜面、足場の端での飛行追従を検証する。
void CheckFlyingFollow(toy::Application& app, int hz, FollowTrial trial, float distance = 8.f)
{
    const float dt = 1.f / hz;
    toy::Actor floor(&app);
    auto* ground = floor.CreateComponent<toy::ColliderComponent>();
    ground->SetFlags(toy::C_GROUND);
    ground->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-30, -1, -30), Vector3(30, 0, 120));
    floor.ComputeWorldTransform();
    auto resolve = [&](const std::string& id)
    {
        auto data = Open(oni, id);
        auto resolver = rt::CharacterResolver::ForRuntime(DefinitionPaths(*app.GetAssetManager()), data);
        return ResolveCharacter(resolver, data);
    };
    rt::CharacterRuntime hero(&app, resolve("Momotaro"), {}, nullptr);
    auto& leader = hero.GetBody();
    rt::CharacterRuntime ally(&app, resolve("HisuiCompanion"), {}, &leader);
    auto& bird = ally.GetBody();
    auto tick = [&]
    {
        ally.Update(dt);
        app.GetActorManager()->Update(dt, false);
        app.GetPhysWorld()->Step();
        CHECK(ally.Machine().Current() == "Follow" && ally.GetBehavior()->Diagnostic().empty());
        CHECK(!bird.IsAttacking() && !bird.IsAttackColliderActive());
    };
    leader.SetPosition(Vector3(0, 0, 6));
    for (int i = 0; i < hz; ++i)
    {
        tick();
    }
    CHECK(bird.IsGrounded());
    if (trial == FollowTrial::Steep)
    {
        // 山道の折り返しを直進すると急斜面に当たる。左右には平坦な迂回路がある。
        auto& terrain = app.GetPhysWorld()->Terrain();
        terrain.SetPolygons({
            {Vector3(-2, 0, 5), Vector3(-2, 4, 7), Vector3(2, 0, 5)},
            {Vector3(2, 0, 5), Vector3(-2, 4, 7), Vector3(2, 4, 7)}
        });
        leader.SetPosition(Vector3(0, 0, 16));
        bool flying{}, detoured{};
        for (int i = 0; i < 7 * hz; ++i)
        {
            tick();
            flying |= bird.Gravity()->AtAltitude();
            detoured |= std::abs(bird.GetPosition().x) > 2.f;
        }
        terrain.SetPolygons({});
        std::cout << "Steep Hz=" << hz << " z=" << bird.GetPosition().z << " detour=" << detoured << std::endl;
        CHECK(flying && detoured && bird.IsGrounded() && GetDistanceXZ(bird, leader.GetPosition()) < 4.f);
        return;
    }
    if (trial == FollowTrial::Ledge || trial == FollowTrial::RaisedLeader)
    {
        if (trial == FollowTrial::RaisedLeader)
        {
            CHECK(leader.Gravity()->BeginAltitudeControl(7.f, 14.f, 14.f));
            for (int i = 0; i < hz; ++i)
            {
                tick();
            }
            CHECK(leader.GetPosition().y > 6.f);
        }
        // 水平距離だけなら待機範囲。通常の停止距離で止まると上段に残る。
        toy::Actor ledge(&app);
        auto* platform = ledge.CreateComponent<toy::ColliderComponent>();
        platform->SetFlags(toy::C_GROUND | toy::C_WALL);
        platform->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-6, 0, -6), Vector3(6, 8, 3));
        ledge.ComputeWorldTransform();
        bird.SetPosition(Vector3(0, bird.GetPosition().y + 8, 0));
        leader.SetPosition(Vector3(0, leader.GetPosition().y, 5.5f));
        for (int i = 0; i < 6 * hz; ++i)
        {
            tick();
        }
        std::cout << "Ledge Hz=" << hz << " y=" << bird.GetPosition().y << " z=" << bird.GetPosition().z << std::endl;
        CHECK(bird.IsGrounded() && bird.GetPosition().y < 1.f && bird.GetPosition().z > 3.f);
        return;
    }
    if (trial != FollowTrial::Terrain)
    {
        // 戦闘飛行の制限より長く追従してから、進行方向に敵を出現させる。
        const bool rising = trial == FollowTrial::Rise;
        for (int i = 0; i < (rising ? hz / 4 : 5 * hz); ++i)
        {
            leader.SetPosition(Vector3(0, 0, bird.GetPosition().z + 8));
            tick();
        }
        if (trial == FollowTrial::Hover || trial == FollowTrial::Land)
        {
            leader.SetPosition(Vector3(0, 0, bird.GetPosition().z + 3));
            for (int i = 0; i < (trial == FollowTrial::Land ? hz * 3 / 5 : hz / 4); ++i)
            {
                tick();
            }
        }
        CHECK(bird.Gravity()->IsAltitudeControlled());
        CHECK(bird.Gravity()->IsLanding() == (trial == FollowTrial::Land));
        CHECK(bird.Gravity()->AtAltitude() == (!rising && trial != FollowTrial::Land));
        if (trial == FollowTrial::Hover)
        {
            CHECK(bird.MotionPlayer()->CurrentClip() == 15);
        }
        const auto start = bird.GetPosition();
        leader.SetPosition(Vector3(3, 0, start.z + 5));
        rt::CharacterRuntime foe(&app, resolve("Orc"), {}, &leader);
        auto& target = foe.GetBody();
        target.Gravity()->SetTickEnabled(false);
        const float direction = bird.GetForward().z < 0 ? -1.f : 1.f;
        target.SetPosition(Vector3(0, 0, start.z + direction * distance));
        target.GetActorHandle().Resolve()->ComputeWorldTransform();
        if (trial == FollowTrial::Forced)
        {
            ally.Request({rt::Operation::Change, "Battle"});
        }
        const int hp = target.GetStatus()->hp;
        toy::Actor wall(&app);
        int detected{}, first{}, hits{};
        bool landing{};
        std::cout << "Follow trial=" << static_cast<int>(trial) << " distance=" << distance << std::endl;
        for (int frame = 1; frame <= 5 * hz; ++frame)
        {
            const int before = target.GetStatus()->hp;
            ally.Update(dt);
            app.GetActorManager()->Update(dt, false);
            app.GetPhysWorld()->Step();
            CHECK(ally.GetBehavior()->Diagnostic().empty());
            if (!detected && ally.Machine().Current() == "Battle")
            {
                detected = frame;
                CHECK(frame <= hz / 5);
                CHECK(!rising || !bird.Gravity()->AtAltitude());
                CHECK(trial == FollowTrial::Forced || ally.Reason() == "ToyKit.TargetSeen");
                if (trial == FollowTrial::Blocked)
                {
                    // 発見後、射程に入る前に壁を置いて横移動でも射線が通らないようにする。
                    auto* obstacle = wall.CreateComponent<toy::ColliderComponent>();
                    obstacle->SetFlags(toy::C_WALL);
                    obstacle->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-5, -1, -.1f), Vector3(5, 12, .1f));
                    wall.SetPosition(Vector3(0, 0, start.z + 14));
                    wall.ComputeWorldTransform();
                }
                if (trial == FollowTrial::Regroup)
                {
                    leader.SetPosition(Vector3(0, 0, start.z - 22));
                }
            }
            if (target.GetStatus()->hp < before)
            {
                ++hits;
                if (!first)
                {
                    first = frame;
                }
            }
            if (bird.Gravity()->IsLanding())
            {
                landing = true;
            }
            if (bird.IsGrounded())
            {
                break;
            }
            if (bird.IsAttacking() && trial != FollowTrial::Regroup)
            {
                CHECK(!landing && bird.Gravity()->AtAltitude());
                if (!hits)
                {
                    CHECK(bird.MotionPlayer()->CurrentClip() == 7);
                }
            }
            if (!rising)
            {
                CHECK(bird.MotionPlayer()->CurrentClip() != 14);
            }
        }
        CHECK(detected && landing && bird.IsGrounded());
        if (trial == FollowTrial::Blocked)
        {
            CHECK(!hits && std::abs(bird.GetPosition().x - start.x) > 1.f);
            return;
        }
        if (trial == FollowTrial::Forced || trial == FollowTrial::Land || trial == FollowTrial::Regroup)
        {
            CHECK(!hits && hp == target.GetStatus()->hp);
            return;
        }
        std::cout << "Follow to battle Hz=" << hz << " distance=" << distance
                  << " first=" << first * dt << " detected=" << detected * dt << " hits=" << hits << std::endl;
        CHECK(hits == 3 && hp - target.GetStatus()->hp == 9);
        if (distance == 8 && !rising)
        {
            CHECK(first * dt < 1.3f);
        }
        if (trial == FollowTrial::Glide && distance == 8)
        {
            // 着地直後に追従へ戻し、再使用待ちが残る間にもう一度発見させる。
            target.SetPosition(Vector3(0, 0, start.z + 40));
            leader.SetPosition(Vector3(0, 0, start.z + 8));
            for (int i = 0; i < hz / 4; ++i)
            {
                tick();
            }
            CHECK(bird.Gravity()->IsAltitudeControlled());
            leader.SetPosition(Vector3(3, 0, start.z + 5));
            target.SetPosition(Vector3(0, 0, start.z + 8));
            const auto rejoin = bird.GetPosition();
            int waiting{};
            for (int i = 0; i < 2 * hz && !bird.IsAttacking(); ++i)
            {
                ally.Update(dt);
                app.GetActorManager()->Update(dt, false);
                app.GetPhysWorld()->Step();
                CHECK(!bird.IsGrounded() && !bird.Gravity()->IsLanding());
                if (bird.MotionPlayer()->CurrentClip() == 15)
                {
                    ++waiting;
                }
            }
            CHECK(waiting > 0 && bird.IsAttacking() && GetDistanceXZ(bird, rejoin) < .1f);
        }
        return;
    }
    for (int i = 0; i < 5 * hz; ++i)
    {
        leader.SetPosition(Vector3(0, 0, bird.GetPosition().z + 8));
        tick();
        CHECK(bird.Gravity()->IsAltitudeControlled());
    }
    CHECK(bird.GetPosition().z > 48 && bird.MotionPlayer()->CurrentClip() == 16);
    CHECK(!bird.GetBodyCollider()->HasAnyFlag(toy::C_GROUND | toy::C_WALL));
    CHECK(bird.IsPlayerTeamBody() && bird.GetBodyCollider()->GetEnabled());
    leader.SetPosition(Vector3(0, 0, bird.GetPosition().z + 3.5f));
    for (int i = 0; i < hz / 4; ++i)
    {
        tick();
    }
    CHECK(bird.MotionPlayer()->CurrentClip() == 15);
    leader.SetPosition(Vector3(0, 0, bird.GetPosition().z + 8));
    tick();
    CHECK(bird.MotionPlayer()->CurrentClip() == 16 && bird.Gravity()->AtAltitude());
    for (int i = 0; i < 2 * hz; ++i)
    {
        tick();
    }
    CHECK(bird.IsGrounded() && bird.MotionPlayer()->CurrentClip() == 0);
    CHECK(bird.GetBodyCollider()->HasFlag(toy::C_GROUND | toy::C_WALL));
    CHECK(std::abs(GetDistanceXZ(bird, leader.GetPosition()) - 3.5f) < .01f);

    auto& terrain = app.GetPhysWorld()->Terrain();
    CHECK(terrain.PolygonCount() == 0);
    const float base = bird.GetPosition().z;
    terrain.SetPolygons({
        {Vector3(-10, 0, base), Vector3(-10, 15, base + 20), Vector3(10, 0, base)},
        {Vector3(10, 0, base), Vector3(-10, 15, base + 20), Vector3(10, 15, base + 20)}
    });
    // 傾斜を配置したので足コライダーのオフセットを含めて接地を再計算する。
    tick();
    CHECK(bird.IsGrounded());
    leader.Gravity()->SetTickEnabled(false);
    leader.SetPosition(Vector3(0, 12, base + 16));
    for (int i = 0; i < 2 * hz; ++i)
    {
        tick();
        if (i >= hz / 2)
        {
            CHECK(bird.Gravity()->AtAltitude() && bird.MotionPlayer()->CurrentClip() == 16);
        }
    }
    const float climb = bird.GetPosition().z - base;
    std::cout << "Follow slope Hz=" << hz << " climb=" << climb << std::endl;
    CHECK(climb > 8.f && climb < 11.f && bird.Gravity()->AtAltitude());
    // 横滑空でも昇降速度を超えず、左右どちらへ回っても半径を保つ。
    const auto slopeStart = bird.GetPosition();
    leader.SetPosition(slopeStart + Vector3(6, 0, 0));
    character::StateTuning tuning{};
    const auto glide = rt::CharacterResolver::ForRuntime(DefinitionPaths(*app.GetAssetManager()),
        Open(oni, "HisuiCompanion")).registry.actions.at("ToyKit.Glide");
    for (float speed : {4.f, 14.f})
    {
        tuning.combat.strafeSpeed = speed;
        for (float side : {-1.f, 1.f})
        {
            bird.SetPosition(slopeStart);
            CHECK(glide.handler(bird, {.target = &leader, .dt = dt, .offset = {.x = side}, .tuning = &tuning}));
            CHECK(std::abs(GetDistanceXZ(bird, leader.GetPosition()) - 6.f) < .001f);
            const float travel = (bird.GetPosition().z - slopeStart.z) * -side / dt;
            std::cout << "Glide speed=" << speed << " side=" << side << " travel=" << travel << std::endl;
            CHECK(std::abs(travel - std::min(speed, .95f * 5.f / .75f)) < .05f);
        }
    }
    bird.SetPosition(slopeStart);
    leader.SetPosition(Vector3(0, 0, base - 6));
    for (int i = 0; i < 3 * hz; ++i)
    {
        tick();
    }
    CHECK(bird.IsGrounded() && bird.GetPosition().z < base);
    terrain.SetPolygons({});

    // 目的地側に支持面がない場合、最後の足場で降りて歩行に戻る。
    bird.SetPosition(Vector3(0, bird.GetPosition().y, 115));
    leader.SetPosition(Vector3(0, 0, 135));
    bool blockedLanding{};
    for (int i = 0; i < 3 * hz; ++i)
    {
        tick();
        if (bird.Gravity()->IsLanding())
        {
            blockedLanding = true;
        }
        if (blockedLanding && bird.IsGrounded())
        {
            break;
        }
    }
    CHECK(blockedLanding && bird.IsGrounded() && bird.GetPosition().z <= 120.01f);
    leader.SetPosition(Vector3(0, 0, bird.GetPosition().z - 10));
    tick();
    CHECK(!bird.Gravity()->IsAltitudeControlled() && bird.MotionPlayer()->CurrentClip() == 1);
}

enum class AllyTrial { Benchmark, ReAim, Regroup, Damage, LostTarget, Death };

// 同じ距離から動かない敵を攻撃させ、初撃と30秒間の攻撃量を比較する。
void CheckCompanionBattle(toy::Application& app, const std::string& id, const std::string& opponent,
                          int hz = 60, float distance = 8.f, AllyTrial trial = AllyTrial::Benchmark)
{
    auto make = [&](CharacterDesc data, Prefab* leader)
    {
        auto resolver = rt::CharacterResolver::ForRuntime(DefinitionPaths(*app.GetAssetManager()), data);
        auto runtime = std::make_unique<rt::CharacterRuntime>(&app, ResolveCharacter(resolver, data),
                                                            AgentPlacement{}, leader);
        auto& body = runtime->GetBody();
        if (auto* gravity = body.GetActorHandle().Resolve()->GetComponent<toy::GravityComponent>())
        {
            gravity->SetTickEnabled(false);
        }
        return runtime;
    };
    toy::Actor floor(&app);
    auto* ground = floor.CreateComponent<toy::ColliderComponent>();
    ground->SetFlags(toy::C_GROUND);
    ground->GetBoundingVolume()->ComputeBoundingVolume(Vector3(70, -1, -40), Vector3(130, 0, 40));
    floor.ComputeWorldTransform();
    auto hero = make(Open(oni, "Momotaro"), nullptr);
    auto& leader = hero->GetBody();
    leader.SetPosition(Vector3(97, 0, 0));
    auto foe = Open(oni, opponent);
    foe.parameters.SetInt("maxHp", 10000);
    auto dummy = make(foe, &leader);
    auto& target = dummy->GetBody();
    target.SetPosition(Vector3(100, 0, distance));
    auto ally = make(Open(oni, id), &leader);
    auto& body = ally->GetBody();
    body.SetPosition(Vector3(100, 0, 0));
    const bool flying = id == "HisuiCompanion";
    const bool tracking = id == "InumaruCompanion";
    if (tracking)
    {
        // 桃太郎に向かっている途中でも背後の敵を自力で捕捉する。
        body.SetRotation(Quaternion(Vector3::UnitY, Math::Pi));
        CHECK(body.GetForward().z < 0.f);
    }
    if (flying)
    {
        body.Gravity()->SetTickEnabled(true);
    }
    // 初回の衝突検出より前に、生成位置からテスト配置へ全員の判定を更新する。
    app.GetActorManager()->Update(1.f / 60.f, false);
    app.GetPhysWorld()->Step();
    if (flying)
    {
        // 登場位置から足裏が床に着くまで待ち、接地後の初手を比較する。
        for (int i = 0; i < 60 && !body.IsGrounded(); ++i)
        {
            app.GetActorManager()->Update(1.f / 60.f, false);
            app.GetPhysWorld()->Step();
        }
        CHECK(body.IsGrounded());
    }
    if (!tracking)
    {
        ally->SetTarget(&target);
    }
    if (distance == 8 && (id == "InumaruCompanion" || flying))
    {
        const auto action = id == "InumaruCompanion" ? "ToyKit.Rush" : "ToyKit.ProjectileAttack";
        const auto& spec = ally->Actions().actions.at(action);
        CHECK(spec.create && spec.canStart(body, {.target = &target}) == !flying);
        if (flying)
        {
            CHECK(body.Gravity()->BeginAltitudeControl(2.5f, 5.f, 5.f));
            body.Gravity()->OnUpdate(.6f);
            CHECK(!spec.canStart(body, {.target = &target}));
            body.Gravity()->BeginLanding();
            body.Gravity()->OnUpdate(.6f);
            CHECK(ally->Actions().actions.at("ToyKit.BeginAim").handler(body, {}));
            body.Gravity()->OnUpdate(.6f);
            CHECK(spec.canStart(body, {.target = &target}));
        }
        toy::Actor wall(&app);
        auto* obstacle = wall.CreateComponent<toy::ColliderComponent>();
        obstacle->SetFlags(toy::C_WALL);
        obstacle->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-4, -1, -.1f), Vector3(4, 12, .1f));
        wall.SetPosition(Vector3(100, 0, 4));
        wall.ComputeWorldTransform();
        app.GetPhysWorld()->Step();
        CHECK(!spec.canStart(body, {.target = &target}));
        obstacle->SetEnabled(false);
        if (flying)
        {
            body.Gravity()->BeginLanding();
            body.Gravity()->OnUpdate(.6f);
            CHECK(body.IsGrounded());
        }
    }
    if (!tracking)
    {
        ally->Request({rt::Operation::Change, "Battle"});
    }
    int first{}, hits{};
    const float dt = 1.f / hz;
    auto tick = [&]
    {
        ally->Update(dt);
        app.GetPhysWorld()->Step();
        app.GetActorManager()->Update(dt, false);
    };
    const int hp = target.GetStatus()->hp;
    if (distance != 8)
    {
        // 物理の押し戻しに先立って、指定した間合いでの判断だけを確認する。
        if (distance == 5 && body.GetForward().z > 0)
        {
            // 後退は逃走方向に向いてから始まる。
            body.SetRotation(Quaternion(Vector3::UnitY, Math::Pi));
        }
        body.SetPosition(Vector3(100, body.GetPosition().y, 0));
        target.SetPosition(Vector3(100, 0, distance));
        body.GetActorHandle().Resolve()->ComputeWorldTransform();
        target.GetActorHandle().Resolve()->ComputeWorldTransform();
        const auto graph = rt::ReadDefinition(oni.game / "KitGear/StateGraphs" / (id + ".json"));
        const auto& battle = graph.states.at(1);
        CHECK(battle.id == "Battle");
        const bool inReach = distance <= battle.parameters.at("attackRange") &&
                             distance <= body.MeleeReach(target.GetBodyCollider());
        ally->Update(dt);
        std::cout << "Ally distance=" << distance << " clip=" << body.MotionPlayer()->CurrentClip()
                  << " reach=" << body.MeleeReach(target.GetBodyCollider()) << " state=" << ally->Machine().Current() << std::endl;
        CHECK(body.Gravity()->IsAltitudeControlled() == (distance >= 6 && distance <= 10));
        CHECK(body.IsAttacking() == inReach);
        if (distance == 5 || distance == 11)
        {
            CHECK(distance == 5 ? body.GetPosition().z < 0 : body.GetPosition().z > 0);
        }
        return;
    }
    bool moved{}, recovered{};
    int interrupted{}, flights{};
    const int seconds = trial == AllyTrial::Benchmark ? 30 : trial == AllyTrial::Regroup ? 6 : 3;
    for (int frame = 1; frame <= seconds * hz; ++frame)
    {
        const auto before = target.GetStatus()->hp;
        const bool grounded = body.IsGrounded();
        tick();
        if (trial == AllyTrial::Damage && interrupted && body.IsGrounded())
        {
            recovered = true;
        }
        if (flying && grounded && body.Gravity()->IsAltitudeControlled())
        {
            ++flights;
            if (trial == AllyTrial::Damage && flights == 2)
            {
                CHECK(recovered && (frame - interrupted + 1) * dt >= 1.4f);
            }
        }
        if (flying && body.IsAttacking())
        {
            CHECK(body.Gravity()->AtAltitude() && !body.IsAttackColliderActive());
            if (trial != AllyTrial::Benchmark && !moved && body.MotionPlayer()->GetNormalizedTime() >= .45f)
            {
                moved = true;
                if (trial == AllyTrial::Regroup)
                {
                    leader.SetPosition(Vector3(100, 0, -20));
                }
                else if (trial == AllyTrial::Damage || trial == AllyTrial::Death)
                {
                    interrupted = frame;
                    body.ReceiveHit({{"damage", trial == AllyTrial::Death ? 10000 : 1}});
                }
                else if (trial == AllyTrial::LostTarget)
                {
                    target.ReceiveHit({{"damage", 20000}});
                }
                else
                {
                    target.SetPosition(Vector3(104, 0, 8));
                }
            }
        }
        if (target.GetStatus()->hp < before)
        {
            if (!first)
            {
                first = frame;
            }
            ++hits;
        }
    }
    const int damage = hp - target.GetStatus()->hp;
    if (trial != AllyTrial::Benchmark)
    {
        std::cout << "Ally trial=" << int(trial) << " Hz=" << hz << " damage=" << damage
                  << " flights=" << flights << " state=" << ally->Machine().Current() << std::endl;
        if (trial == AllyTrial::Damage)
        {
            // 被弾で残弾を中止。着地と再使用待ちを経て、再度離陸できる。
            CHECK(moved && recovered && flights == 2 && damage == 3);
            return;
        }
        CHECK(moved && flights == (trial == AllyTrial::Regroup ? 2 : 1) && !body.Gravity()->IsAltitudeControlled());
        if (trial == AllyTrial::Death)
        {
            CHECK(body.IsDefeated() && damage == 0);
            return;
        }
        CHECK(body.IsGrounded());
        if (trial == AllyTrial::LostTarget)
        {
            CHECK(target.IsDefeated() && ally->Machine().Current() == "Follow");
            return;
        }
        CHECK(damage == (trial == AllyTrial::ReAim ? 6 : 3));
        if (trial == AllyTrial::Regroup)
        {
            CHECK(GetDistanceXZ(body, leader.GetPosition()) <= 8 && ally->Machine().Current() == "Follow");
        }
        return;
    }
    target.SetCollisionEnabled(false);
    // 戦闘の計測で固定した重力を戻し、実際の足裏で合流経路を検査する。
    leader.Gravity()->SetTickEnabled(true);
    body.Gravity()->SetTickEnabled(true);
    leader.SetPosition(Vector3(100, 0, -25));
    int recover{};
    while (recover < 360 && GetDistanceXZ(body, leader.GetPosition()) > 8.f)
    {
        tick();
        ++recover;
    }
    std::cout << "Ally " << id << " " << opponent << " first=" << first * dt << " hits=" << hits
              << " damage=" << damage << " flights=" << flights << " regroup=" << recover * dt << std::endl;
    CHECK(first && hits);
    if (id == "SarukichiCompanion")
    {
        CHECK(hits >= 3 && hits <= 30 && damage == hits * 4);
    }
    if (id == "HisuiCompanion")
    {
        CHECK(hits >= 6 && damage == hits * 3);
    }
    if (id == "InumaruCompanion")
    {
        CHECK(first <= 24 && hits >= 2);
    }
    CHECK(recover < 360 && ally->Machine().Current() == "Follow");
    CHECK(!body.IsAttackColliderActive() && leader.GetStatus()->hp == leader.GetStatus()->maxHp);
    CHECK(ally->GetBehavior()->Diagnostic().empty());
}

enum class VolleyTrial { Still, Dodge, Obstacle, Approach, Interrupt, Dog, Timeout };

void CheckHisuiBattle(toy::Application& app, float distance, int hz, VolleyTrial trial = VolleyTrial::Still)
{
    const float dt = 1.f / hz;
    toy::Actor floor(&app);
    auto* ground = floor.CreateComponent<toy::ColliderComponent>();
    ground->SetFlags(toy::C_GROUND);
    ground->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-30, -1, -30), Vector3(30, 0, 30));
    floor.ComputeWorldTransform();
    auto resolve = [&](const std::string& id)
    {
        auto data = Open(oni, id);
        if (id == "Hisui" && trial == VolleyTrial::Timeout)
        {
            // 上昇に約3秒かけ、射線が通っていても三連射の時間が残らない状況を作る。
            data.flight->riseSpeed = .85f;
        }
        auto resolver = rt::CharacterResolver::ForRuntime(DefinitionPaths(*app.GetAssetManager()), data);
        return ResolveCharacter(resolver, data);
    };
    toy::Actor wall(&app);
    if (trial == VolleyTrial::Obstacle)
    {
        auto* obstacle = wall.CreateComponent<toy::ColliderComponent>();
        obstacle->SetFlags(toy::C_WALL);
        obstacle->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-10, 0, -.2f), Vector3(10, 12, .2f));
        wall.SetPosition(Vector3(0, 0, 4));
        wall.ComputeWorldTransform();
    }
    rt::CharacterRuntime hero(&app, resolve(trial == VolleyTrial::Dog ? "InumaruCompanion" : "Momotaro"), {}, nullptr);
    auto& target = hero.GetBody();
    rt::CharacterRuntime enemy(&app, resolve("Hisui"), {}, &target);
    auto& body = enemy.GetBody();
    body.SetPosition(Vector3(0, 0, 0));
    target.SetPosition(Vector3(0, 0, distance));
    auto step = [&]
    {
        app.GetActorManager()->Update(dt, false);
        app.GetPhysWorld()->Step();
    };
    step();
    enemy.Request({rt::Operation::Change, "Battle"});
    const int hp = target.GetStatus()->hp;
    bool shot{}, moved{}, landed{}, glided{};
    for (int frame = 0; frame < hz * 4; ++frame)
    {
        enemy.Update(dt);
        step();
        CHECK(enemy.GetBehavior()->Diagnostic().empty());
        if (!frame)
        {
            std::cout << "Hisui distance=" << distance << " clip=" << body.MotionPlayer()->CurrentClip()
                      << " grounded=" << body.IsGrounded() << std::endl;
            CHECK(body.Gravity()->IsAltitudeControlled() == (distance >= 6 && distance <= 12));
            if (distance != 8)
            {
                CHECK(body.MotionPlayer()->CurrentClip() == (distance <= 4 ? 6 : distance == 6 || distance == 12 ? 14 : 1));
                return;
            }
        }
        glided = glided || body.MotionPlayer()->CurrentClip() == 16;
        if (trial == VolleyTrial::Interrupt && frame == 4)
        {
            body.ReceiveHit({{"damage", 1}});
            CHECK(body.Gravity()->IsLanding());
        }
        if (body.IsAttacking())
        {
            CHECK(!body.IsAttackColliderActive());
            CHECK(shot || body.MotionPlayer()->CurrentClip() == 7);
            CHECK(body.Gravity()->AtAltitude());
            shot = true;
            if (trial == VolleyTrial::Approach && !moved)
            {
                target.SetPosition(Vector3(0, 0, 3));
                moved = true;
            }
            if (trial == VolleyTrial::Dodge && !moved && body.MotionPlayer()->GetNormalizedTime() >= .45f)
            {
                target.SetPosition(Vector3(4, 0, distance));
                moved = true;
            }
        }
        if (frame > 0 && body.IsGrounded())
        {
            landed = true;
            break;
        }
    }
    const auto damage = hp - target.GetStatus()->hp;
    std::cout << "Hisui Hz=" << hz << " trial=" << int(trial) << " damage=" << damage
              << " shot=" << shot << " landed=" << landed << std::endl;
    CHECK(landed);
    CHECK(shot == (trial != VolleyTrial::Obstacle && trial != VolleyTrial::Interrupt && trial != VolleyTrial::Timeout));
    CHECK(glided == (trial == VolleyTrial::Obstacle));
    CHECK(damage == (trial == VolleyTrial::Still || trial == VolleyTrial::Dog ? 15 : 0));
    if (trial == VolleyTrial::Still)
    {
        target.SetPosition(Vector3(0, 0, 3));
        for (int i = 0; i < hz * 3 / 2; ++i)
        {
            if (i == hz / 2)
            {
                // Battle 再入場でも着地硬直を短縮・延長しない。
                enemy.Request({rt::Operation::Reset, "Battle"});
            }
            enemy.Update(dt);
            step();
            CHECK(!body.IsAttacking() && body.IsGrounded());
            CHECK(GetDistanceXZ(body, Vector3(0, 0, 0)) < .01f);
        }
        // 硬直終了後は近接攻撃に戻る。
        for (int i = 0; i < hz / 4 && !body.IsAttacking(); ++i)
        {
            enemy.Update(dt);
            step();
        }
        CHECK(body.IsAttacking());
    }
}

// 作品の個体 ID や飛行設定に依存せず、標準の地上戦でも同じ判断を使える。
void CheckGroundCombatPresets(toy::Application& app)
{
    const DefinitionPaths paths(*app.GetAssetManager());
    const auto hero = Open(oni, "Momotaro");
    rt::CharacterRuntime player(&app, ResolveCharacter(rt::CharacterResolver::ForRuntime(paths, hero), hero), {}, nullptr);
    auto& target = player.GetBody();
    for (const auto* language : {"Lua", "C++"})
    {
        for (bool rush : {true, false})
        {
            auto data = Open(oni, rush ? "Inumaru" : "Hisui");
            data.id = "GroundFighter";
            if (!rush)
            {
                data.flight.reset();
                data.FindAction<toy::kit::ProjectileAttackDesc>()->airborne = false;
            }
            auto resolver = rt::CharacterResolver::ForRuntime(paths, data);
            const auto* preset = rush ? "ToyKit.Preset.RushAndMelee" : "ToyKit.Preset.RangedAndMelee";
            rt::StateGraph trial{data.stateGraph, "Fight", {{"Fight", preset, {}, {}, language}}, {}};
            std::string last;
            resolver.registry.onResult = [&](const auto& id, auto result, auto)
            {
                if (result == rt::ActionResult::Started)
                {
                    last = id;
                }
            };
            for (float distance : {9.f, 1.5f})
            {
                last.clear();
                target.SetPosition(Vector3(0, 0, distance));
                rt::CharacterRuntime fighter(&app, ResolveCharacter(resolver, data, &trial), {}, &target);
                fighter.SetTarget(&target);
                fighter.Update(1.f / 60.f);
                CHECK(fighter.GetBehavior()->Diagnostic().empty());
                CHECK(last == (distance < 2 ? "ToyKit.Melee" : rush ? "ToyKit.Rush" : "ToyKit.ProjectileAttack"));
            }
        }
    }
}

void CheckInumaruRush(toy::Application& app)
{
    auto dog = Open(oni, "Inumaru"), hero = Open(oni, "Momotaro");
    auto registry = [&](const CharacterDesc& data) {
        return rt::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(*app.GetAssetManager()), data);
    };
    rt::CharacterRuntime player(&app, ResolveCharacter(registry(hero), hero), {}, nullptr);
    auto& target = player.GetBody();
    target.SetPosition(Vector3(0, 0, 10));
    // 個体名に依存せず、突進設定を持つ別の敵でも同じグラフを利用できる。
    auto other = dog;
    other.id = "OtherEnemy";
    CHECK(registry(other).registry.actions.contains("ToyKit.Rush"));
    other.RemoveActions<toy::kit::RushDesc>();
    auto missing = registry(other);
    CHECK(!missing.registry.actions.contains("ToyKit.Rush"));
    bool rejected{};
    try
    {
        ResolveCharacter(missing, other);
    }
    catch (const std::exception& error)
    {
        rejected = std::string_view(error.what()).find("ToyKit.Rush") != std::string_view::npos;
    }
    CHECK(rejected);
    rt::CharacterRuntime enemy(&app, ResolveCharacter(registry(dog), dog), {}, &target);
    auto& body = enemy.GetBody();
    auto* collider = AttackCollider(body);
    auto* mesh = collider->GetOwner()->GetComponent<toy::SkeletalMeshComponent>();
    CHECK(mesh);
    // 出現フェード後の通常描画を確認する。
    mesh->SetOpacity(1.f);
    mesh->OnUpdate(1.f / 60.f);
    auto drawsRedGlow = [&] {
        toy::RenderQueue queue;
        mesh->GatherRenderItems(queue);
        CHECK(!queue.Items().empty());
        for (const auto& item : queue.Items())
        {
            if (item.type != toy::RenderItemType::SkinnedMesh || item.blend != toy::BlendMode::Additive) continue;
            const auto& payload = queue.GetSkinnedMeshPayload(item.payloadIndex);
            const auto color = payload.overrideColorValue;
            if (payload.overrideColor && color.x > .8f && color.y < .1f && color.z < .1f)
            {
                CHECK(item.depthTest && !item.depthWrite);
                return true;
            }
        }
        return false;
    };
    CHECK(!drawsRedGlow());
    const int dogHp = body.GetStatus()->hp;
    int received = 0;
    auto listener = body.OnAttackReceived().Subscribe([&](const auto&) { ++received; });
    auto rush = enemy.Actions().actions.at("ToyKit.Rush").create();
    CHECK(rush->TryStart(body, {.target = &target}));
    CHECK(collider->GetEnabled() && collider->GetKnockback().distance == 8.f);
    CHECK(drawsRedGlow());
    CHECK(rush->Update(body, .1f) == rt::ActionStatus::Running);
    CHECK(body.GetPosition().z > 2.f);
    target.SetAttackColliderActive(true);
    body.OnCollision().Emit({AttackCollider(target), body.Hurtboxes().front()});
    target.SetAttackColliderActive(false);
    CHECK(body.GetStatus()->hp == dogHp && received == 0);
    const int hp = target.GetStatus()->hp;
    target.OnCollision().Emit({collider, target.Hurtboxes().front()});
    CHECK(target.GetStatus()->hp == hp - dog.combat->hitParameters.GetInt("damage").value() && !target.IsMovable());
    CHECK(!collider->GetEnabled() && rush->Update(body, .1f) == rt::ActionStatus::Completed);
    CHECK(!drawsRedGlow());
    rush->Finish(body, {});
    CHECK(collider->GetKnockback() == body.GetAttackKnockback());
    auto cancelled = enemy.Actions().actions.at("ToyKit.Rush").create();
    CHECK(cancelled->TryStart(body, {.target = &target}));
    cancelled->Finish(body, {.status = rt::ActionStatus::Cancelled});
    CHECK(!collider->GetEnabled() && collider->GetKnockback() == body.GetAttackKnockback());
    CHECK(!drawsRedGlow());
    CHECK(body.PlayAttack(dog.ResolveMotions().attack, dog.ResolveMotions().idle, {}));
    CHECK(body.IsAttacking() && !body.IsAttackColliderActive());
    CHECK(drawsRedGlow());
    body.ReceiveHit({{"damage", 10}});
    CHECK(body.GetStatus()->hp == dogHp && received == 0);
    body.CancelAttack();
    CHECK(!drawsRedGlow());
    body.ReceiveHit({{"damage", 10}});
    CHECK(body.GetStatus()->hp == dogHp - (10 - dog.parameters.GetInt("defense").value()) && received == 1);
}

// モデルとグラフは実作品から借り、各経路の期待値は JSON への変換前に決める。
void CheckCharacterRoutes(toy::Application& app, bool writing)
{
    using Routes = std::array<CharacterDesc, 3>;
    Routes players, enemies, enemiesWithoutHp;
    struct Case { const char* id; CharacterRole role; bool combat; int hp; };
    for (const auto& [id, role, combat, hp] : {
             Case{"Momotaro", CharacterRole::Player, true, 73},
             Case{"Momotaro", CharacterRole::Player, false, 30},
             Case{"Noriko", CharacterRole::NPC, false, 0},
             Case{"Orc", CharacterRole::Enemy, true, 73},
             Case{"Orc", CharacterRole::Enemy, true, 0},
             Case{"Ninja", CharacterRole::Companion, true, 73}})
    {
        const Project scratch{!hp && combat ? "NoHealthActors" : combat ? "CombatActors" : "PeacefulActors"};
        const auto source = Open(oni, id);
        CharacterDesc direct;
        direct.id = id;
        direct.role = role;
        direct.model = source.model;
        direct.motions = source.motions;
        if (role == CharacterRole::Player)
        {
            direct.player.emplace();
            direct.motions.jump = 4;
            direct.motions.death = 0;
        }
        direct.stateGraph = source.stateGraph;
        if (role == CharacterRole::NPC)
        {
            // 海苔子の休憩・威嚇はグラフが参照する固定 PlayMotion と一緒に保存する。
            direct.actions = source.actions;
        }
        if (role == CharacterRole::Player && combat)
        {
            // 探索・戦闘グラフから要求する技はキャラクター自身が定義する。
            direct.resources = source.resources;
            direct.actions = source.actions;
        }
        if (combat)
        {
            direct.combat.emplace();
        }
        if (writing)
        {
            // 一時プロジェクトの保存検証にも、技が参照するアイコンを用意する。
            for (const auto& action : direct.ActionsOf<toy::kit::SkillDesc>())
            {
                if (!action.icon.empty())
                {
                    const auto file = scratch.Paths().RequireDefinitionFile(action.icon);
                    fs::create_directories(file.parent_path());
                    fs::copy_file(oni.Paths().RequireDefinitionFile(action.icon), file, fs::copy_options::overwrite_existing);
                }
            }
            SaveCharacter(scratch.Paths(), scratch.Characters(), direct);
        }
        direct.parameters = {{"score", 0}};
        if (hp > 0)
        {
            direct.parameters.SetInt("maxHp", hp);
            direct.parameters.SetInt("despawnOnDeath", role == CharacterRole::Companion ? 0 : 1);
        }
        direct.vision = {83, 23, 2, true};
        direct.appearance.nameHeight = 5.5f;
        direct.body.offset[1] = 0.25f;
        const bool standard = role == CharacterRole::Companion;
        if (direct.combat && !standard)
        {
            direct.combat->hitboxes.front().box.offset[2] = 1.25f;
            direct.combat->hitParameters = {{"damage", 19}, {"fire", 4}};
            direct.combat->knockback.distance = 2.5f;
        }
        if (role == CharacterRole::Player)
        {
            direct.player->breakDistance = 29;
            direct.player->orbitWallCollision = false;
            direct.player->followWallCollision = true;
        }
        if (writing)
        {
            auto edited = Open(scratch, id);
            const auto original = edited;
            edited.parameters = direct.parameters;
            edited.vision = direct.vision;
            edited.appearance = direct.appearance;
            edited.body = direct.body;
            edited.combat = direct.combat;
            edited.player = direct.player;
            SaveCharacter(scratch.Paths(), scratch.Characters(), edited, &original);
        }
        auto input = nlohmann::json::parse(CharacterJson(direct));
        input.erase("scale");
        input.erase("yaw");
        input["body"].erase("scale");
        input["appearance"] = {{"nameHeight", 5.5f}};
        if (standard)
        {
            input["combat"] = nlohmann::json::object();
        }
        auto json = ParseCharacter(input.dump());
        auto saved = Open(scratch, id);
        const Routes routes{direct, json, saved};
        if (role == CharacterRole::Player && combat)
        {
            players = routes;
        }
        if (role == CharacterRole::Enemy)
        {
            (hp ? enemies : enemiesWithoutHp) = routes;
        }
        std::string initial;
        std::array<float, 6> bodyBounds{}, attackBounds{};
        for (const auto& route : routes)
        {
            const auto* data = &route;
            CHECK(*data == direct);
            CHECK(data->vision.fov == 83 && data->vision.distance == 23 &&
                  data->vision.nearDistance == 2 && data->vision.requireLOS);
            CHECK(data->appearance.nameHeight == 5.5f && data->body.offset[1] == 0.25f);
            CHECK(data->appearance.fitToGroundPlane && data->appearance.showHpOnNameBoard);
            CHECK(data->scale == 1 && data->yaw == 180 && data->body.scale == direct.body.scale);
            CHECK(data->combat.has_value() == direct.combat.has_value());
            if (data->combat)
            {
                CHECK(data->combat->hitboxes.front().box.offset == direct.combat->hitboxes.front().box.offset);
                CHECK(data->combat->hitParameters == direct.combat->hitParameters && data->combat->knockback.distance == direct.combat->knockback.distance);
            }
            if (role == CharacterRole::Player)
            {
                CHECK(data->player && !data->player->lockOn.has_value());
                CHECK(data->ResolveLockOn() == combat && MakePlayerCreateInfo(*data).enableLockOnCombat == combat);
                CHECK(data->player->breakDistance == 29);
                CHECK(!data->player->orbitWallCollision && data->player->followWallCollision);
                for (const auto& binding : MotionBindings)
                {
                    CHECK(data->motions.*binding.setting == direct.motions.*binding.setting);
                    CHECK(data->ResolveMotions().*binding.member == direct.ResolveMotions().*binding.member);
                }
            }
            auto resolver = rt::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(*app.GetAssetManager()), *data);
            // 非戦闘用の Player には Melee を要求しないグラフを使用する。
            const rt::StateGraph peaceful{data->id, "Field", {{"Field", "ToyKit.Inactive"}}, {}};
            rt::CharacterRuntime actor(&app, ResolveCharacter(resolver, *data, role == CharacterRole::Player && !combat ? &peaceful : nullptr), {}, nullptr);
            auto& body = actor.GetBody();
            const auto* collider = body.GetBodyCollider();
            CHECK(collider);
            auto* attack = AttackCollider(body);
            CHECK((attack != nullptr) == combat);
            if (data == &routes.front())
            {
                bodyBounds = Bounds(*collider);
                if (attack)
                {
                    attackBounds = Bounds(*attack);
                }
            }
            CHECK(Bounds(*collider) == bodyBounds);
            if (attack)
            {
                CHECK(Bounds(*attack) == attackBounds);
                CHECK(attack->GetHitParameters() == direct.combat->hitParameters);
                const auto& kb = attack->GetKnockback();
                CHECK(kb.enabled == direct.combat->knockback.enabled);
                CHECK(kb.distance == direct.combat->knockback.distance && kb.duration == direct.combat->knockback.duration);
            }
            CHECK(data->parameters == direct.parameters);
            CHECK(!data->parameters.GetInt("hp") && body.GetInt("score") == 0);
            body.SetInt("score", 20);
            CHECK(data->parameters.GetInt("score") == 0);
            CHECK(body.GetStatus().has_value() == (hp > 0));
            body.ReceiveHit({{"fire", 4}});
            body.ReceiveHit({{"damage", -1}});
            if (hp > 0)
            {
                CHECK(body.GetStatus()->maxHp == hp && body.GetInt("hp") == hp);
                CHECK(body.GetStatus()->despawnOnDeath == (role != CharacterRole::Companion));
                body.ReceiveHit({{"damage", 3}, {"fire", 4}});
                CHECK(body.GetStatus()->hp == hp - 3 && body.GetInt("hp") == hp - 3);
                toy::kit::health::Heal(body, std::numeric_limits<int>::max());
                CHECK(body.GetStatus()->hp == hp);
                body.SetInt("defense", 3);
                body.ReceiveHit({{"damage", 10}});
                CHECK(body.GetStatus()->hp == hp - 7);
                body.ReceiveHit({{"damage", 2}});
                CHECK(body.GetStatus()->hp == hp - 8);
                toy::kit::health::Heal(body, 8);
            }
            else
            {
                body.ReceiveHit({{"damage", 3}});
                CHECK(!body.GetInt("hp") && !body.IsDefeated());
            }
            if (data == &routes.front())
            {
                initial = actor.Machine().Current();
                CHECK(!initial.empty());
            }
            CHECK(actor.Machine().Current() == initial);
            if (hp > 0)
            {
                int calls = 0;
                body.SetHitReceiver([&calls](Character& target, const toy::IntParameters& hit) {
                    ++calls;
                    const int damage = hit.GetInt("damage").value_or(0) / 2 + hit.GetInt("fire").value_or(0);
                    target.SetInt("hp", std::max(0, target.GetStatus()->hp - damage));
                });
                body.ReceiveHit({{"damage", 1}});
                CHECK(calls == 1 && body.GetStatus()->hp == hp);
                body.ReceiveHit({{"damage", 6}, {"fire", 2}});
                CHECK(calls == 2 && body.GetStatus()->hp == hp - 5);
                body.ReceiveHit({{"damage", std::numeric_limits<int>::max()}});
                CHECK(calls == 3 && body.IsDefeated() && body.GetStatus()->hp == 0);
            }
        }
    }
    CheckMultipleContacts(app, enemies.front());
    for (size_t i = 0; i < players.size(); ++i)
    {
        CheckPreviewRoute(app, players[i], enemies[i]);
        CheckMeleeRoute(app, players[i], enemies[i], 73);
        CheckMeleeRoute(app, players[i], enemiesWithoutHp[i], 0);
    }
}

void SaveCopies()
{
    auto hero = Open(oni, "Momotaro");
    hero.stateGraph = rt::CharacterResolver::ForProject(game_entry::ProjectData(oni.game), hero).registry.GraphId(hero);
    hero.id = "TrialHero";
    hero.name = "Trial hero";
    hero.player->breakDistance = 17;
    SaveCharacter(oni.Paths(), oni.Characters(), hero);

    auto follower = Open(oni, "Ninja");
    follower.id = "TrialFollower";
    SaveCharacter(oni.Paths(), oni.Characters(), follower);
    CHECK(Open(oni, follower.id).stateGraph == "Ninja");

    auto npc = Open(oni, "Noriko");
    CHECK(npc.motions.custom.at("punch") == 3);
    npc.motions.custom["punch"] = 5;
    npc.id = "TrialGuide";
    npc.name = "Trial guide";
    npc.parameters = {{"visits", -1}};
    BehaviorDraft edits;
    BehaviorDraft::Spec spec;
    spec.defaults = {{"noticeDistance", 8}};
    const auto watch = edits.Add(oni.Paths(), "TrialGuide_Watch", spec, R"lua(
        return {onTick=function(self,ctx)
            assert(ctx:getInt("missing") == nil)
            ctx:setInt("visits", ctx:getInt("visits") + 1)
            ctx:setInt("zero", 0)
            self.state = ctx:distance() < ctx:param("noticeDistance") and "Near" or "Waiting"
            ctx:request("ToyKit.Idle")
        end}
    )lua");
    rt::StateGraph graph{npc.id, "Roam",
        {{"Roam", "ToyKit.Idle", {}, {{"delay", 0.01f}}},
         {"Watch", watch, {}, {{"noticeDistance", 4}}, "Lua"}},
        {{"Roam", "Watch", "ToyKit.AfterDelay"}}};
    edits.Save(oni.Paths(), oni.CurrentEvents(), npc, graph, {}, {}, oni.Characters());
    for (const auto* data : {&hero, &npc})
    {
        CHECK(Open(oni, data->id) == *data);
        std::ofstream expected(data->id + ".expected");
        expected << CharacterJson(*data);
        CHECK(expected.good());
    }
}

// 同じシーンを C++ で起動し、次のプロセスでディスクから再生成する。
void CheckSceneRoutes(toy::Application& app, bool writing)
{
    struct Probe : IScene
    {
        Probe() : IScene("RouteProbe") {}
        bool code = false;
        EnvironmentDesc environment;
        SceneAudioDesc audio{.mode=BGMMode::Stop, .volume=0};
        HudLayoutDesc hud{"RouteProbe", {
            {.id="Title", .type=HudSlotType::Text, .layout={.size=Vector2(200,40)},
             .widget=HudWidgetStyle{.text="Ready"}}
        }};
        void DefineEnvironment() override
        {
            if (code)
            {
                SetEnvironment(environment);
                SetAudio(audio);
            }
        }
        void DefineUI() override { if (code) SetHudLayout(hud); }
    } scene;
    scene.code = writing;
    auto& env = scene.environment;
    env.time = {.hour=17, .minute=23, .running=false, .restoreOnExit=true};
    env.lighting.automatic = false;
    env.lighting.localLights.emplace_back().intensity = 2.5f;
    if (writing)
    {
        const auto studio = oni.game / "KitGear";
        const auto dir = studio / "Scenes/RouteProbe";
        CHECK(fs::create_directory(dir));
        std::ofstream(dir / "Environment.json") << EnvironmentJson(env);
        CHECK(SceneAudioDocument::SaveAs(oni.Paths(), (dir / "Audio.json").string(), scene.audio));
        SaveHudLayout(oni.Paths(), scene.hud, {});
    }
    scene.Init({&app});
    auto* live = scene.GetEnvironment();
    CHECK(live && live->IsCodeDefined() == writing && live->Runtime().Settings() == env);
    CHECK(!live->Runtime().Settings().ResolveAutomaticLighting() && live->Runtime().Light(0)->GetIntensity() == 2.5f);
    CHECK(app.GetTimeOfDaySystem()->GetHour() == 17 && app.GetTimeOfDaySystem()->GetMinute() == 23);
    CHECK(scene.HasCodeAudio() == writing && scene.GetAudio().Settings() == scene.audio);
    CHECK(scene.HasCodeHud() == writing && scene.Hud().Layout() == scene.hud);
    CHECK(scene.Hud().Text("Title") && scene.Hud().Text("Title")->GetText() == "Ready");
    CHECK(scene.CheckScene().empty());
    scene.Unload();
    app.GetActorManager()->Finalize();
}

void EditTrialField()
{
    auto doc = LoadSceneLayout((oni.game / "KitGear/Scenes/Field/Layout.json").string());
    CHECK(doc && doc->desc.player && doc->desc.player->type == "Momotaro");
    // 下書きは構築時に配置行を記録するため、仲間の入れ替えは構築前に準備する。
    doc->desc.companions.clear();
    // 村人と比較用の仲間はテスト用の草原だけに配置する。
    doc->desc.npcs.push_back({.type = "TrialGuide", .position = Vector3(-20, 3, 10), .targetId = "Guide"});
    doc->desc.npcs.push_back({.type = "Noriko", .position = Vector3(18, 3, 10), .targetId = "Guest"});
    gear::LayoutDraft edit(*doc);
    edit.desc.player->type = "TrialHero";
    edit.Add(gear::LayoutDraft::Companion, "Ninja");
    edit.Current().Move(Vector3(3, 0, 0));
    edit.Current().Placement()->onTop = true;
    edit.Add(gear::LayoutDraft::Companion, "TrialFollower");
    edit.Current().Move(Vector3(-3, 0, 0));
    edit.Current().Placement()->onTop = true;
    CHECK(edit.Save(oni.Paths(), *doc));
    const auto reopened = LoadSceneLayout(doc->path);
    CHECK(reopened && reopened->desc == edit.desc);
    PhaseFile phase;
    phase.Open(oni.Paths(), std::filesystem::path(doc->path).parent_path());
    auto& exploration = phase.data.phases.at("Exploration");
    exploration.SetState("Guide", NPCState::Present);
    exploration.SetState("Guest", NPCState::Present);
    phase.Save(oni.Paths(), ProjectEvents(oni.Paths()));
}

struct TrialField : onitaiji::FieldScene
{
    TrialField() : FieldScene("Field", std::make_shared<Inventory>(LoadItemCatalog(oni.Paths())))
    {
    }

    int guides = 0, enemyCount = 0;
    std::map<std::string, IAgent*> fighters;
    using FieldScene::PlayerRuntime;
    using FieldScene::mPlayer;
    void DefineWorld() override
    {
        auto resolve = [this](const std::string& id) {
            const auto& assets = *GetApp()->GetAssetManager();
            auto data = ReadCharacterAsset(DefinitionPaths(assets), DefinitionPaths::Character(id));
            return ResolveCharacterTemplate(rt::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), data), data);
        };
        // 本編と同じ生成関数を通し、各種の最初の個体だけを観測する。
        for (std::string id : {"Ninja", "TrialFollower"})
        {
            auto create = MakeCompanionFactory(resolve(id));
            RegisterCompanion(id, [this, id, create](toy::Application* app, const Vector3& pos, Prefab& leader) {
                auto agent = create(app, pos, leader);
                CHECK(agent);
                fighters.try_emplace(id, agent.get());
                return agent;
            });
        }
        for (std::string id : {"GroveSpirit", "Bunny"})
        {
            auto create = MakeEnemyFactory(resolve(id), EnemyTargeting::PlayerTeam);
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

void CheckSharedModule(toy::Application& app, CharacterDesc npc, const CharacterDesc& hero)
{
    const auto gameRoot = oni.game;
    const std::string module = "TrialShared.lua";
    const std::string original = "return { offset = 1 }";
    const std::string broken = "return require('TrialMissing')";
    SaveScript(game_entry::ProjectData(gameRoot), module, original, nullptr);
    const std::string entry = R"lua(
        local data = require("TrialShared")
        return {onEnter=function(self,ctx) self.value = ctx:param("radius") + data.offset end}
    )lua";
    BehaviorDraft edits;
    BehaviorDraft::Spec spec;
    spec.defaults = {{"radius", 1}};
    const auto near = edits.Add(oni.Paths(), "TrialNear", spec, entry);
    const auto far = edits.Add(oni.Paths(), "TrialFar", spec, entry);
    rt::StateGraph graph{"TrialShared", "Near",
        {{"Near", near, {}, {{"radius", 3}}, "Lua"}, {"Far", far, {}, {{"radius", 7}}, "Lua"}}, {}};
    edits.Save(oni.Paths(), oni.CurrentEvents(), npc, graph, {}, graph.id);
    RuntimePreview preview(app, oni, npc, graph, hero, Vector3(0,0,5));
    auto value = [&](float expected) {
        const auto fields = preview.InspectSelf();
        CHECK(std::ranges::find(fields, "value = " + std::to_string(expected)) != fields.end());
    };
    value(4);
    preview.Request(rt::Operation::Change, "Far");
    preview.Update(.016f);
    value(8);
    SaveScript(game_entry::ProjectData(gameRoot), module, broken, &original);
    CHECK(!preview.Reload());
    value(8);
    SaveScript(game_entry::ProjectData(gameRoot), "TrialMissing.lua", "return { offset = 2 }", nullptr);
    CHECK(preview.Reload());
    value(9);
    preview.Request(rt::Operation::Change, "Near");
    preview.Update(.016f);
    value(5);
}

void CheckDelivery(toy::Application& app)
{
    using namespace game_entry::StarRelay;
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
        if (frame >= 0)
        {
            return toy::SimulationMode::Running;
        }
        return frame == -2 ? toy::SimulationMode::Step : toy::SimulationMode::Paused;
    }

    std::unique_ptr<TrialField> profile;
    Clock::time_point previous;
    std::vector<double> intervals;

    void UpdateGame(float dt) override
    {
        if (profile)
        {
            const auto now = Clock::now();
            if (frame >= 30)
            {
                intervals.push_back(std::chrono::duration<double, std::milli>(now-previous).count());
            }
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
        if (frame == -3)
        {
            probe = GetActorManager()->Create<Probe>();
        }
        if (frame == -2)
        {
            CHECK(probe->updates == 0);
        }
        if (frame == -1 || frame == 0)
        {
            CHECK(probe->updates == 1 && probe->elapsed == toy::SimulationStepSeconds);
        }
        if (frame == 0)
        {
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&quit));
        }
        ++frame;
    }

    bool mCombatOnly{};
    bool writing;
    explicit Workflow(bool write) : writing(write) { oni.Mount(*GetAssetManager()); }

    void Switch(const Project& project)
    {
        GetRenderer()->WaitIdle();
        GetActorManager()->Finalize();
        GetAssetManager()->UnloadData(toy::Mount::Assets);
        GetAssetManager()->UnloadData(game_entry::ProjectData::Root);
        project.Mount(*GetAssetManager());
    }

    void ProfileField(int count)
    {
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
        for (int i = 0; i < 60; ++i)
        {
            step();
        }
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
        {
            rss = info.resident_size / 1048576.0;
        }
#endif
        const auto live = LuaEngine::LiveStates() - baseline;
        std::cout << "Field profile npc=" << count << " lua=" << live
                  << " init_ms=" << std::chrono::duration<double, std::milli>(ready-start).count()
                  << " median_us=" << times[150] << " p95_us=" << times[284]
                  << " rss_MiB=" << rss << std::endl;
        // TrialHero, Noriko and both followers have two Lua states each.
        CHECK(live == count + 8 + field.enemyCount * 3);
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
    }

    void CheckCombatActions()
    {
        CheckGroundCombatPresets(*this);
        CheckInumaruRush(*this);
        for (float distance : {3.f, 4.f, 5.f, 6.f, 12.f, 13.f})
        {
            CheckHisuiBattle(*this, distance, 60);
        }
        for (int hz : {20, 60})
        {
            for (float distance : {2.f, 3.f, 5.f, 6.f, 8.f, 10.f, 11.f})
            {
                CheckCompanionBattle(*this, "HisuiCompanion", "Orc", hz, distance, AllyTrial::ReAim);
            }
            for (auto trial : {AllyTrial::Regroup, AllyTrial::Damage, AllyTrial::LostTarget, AllyTrial::Death})
            {
                CheckCompanionBattle(*this, "HisuiCompanion", "Orc", hz, 8.f, trial);
            }
            for (auto trial : {VolleyTrial::Still, VolleyTrial::Dodge, VolleyTrial::Obstacle,
                               VolleyTrial::Approach, VolleyTrial::Interrupt, VolleyTrial::Dog, VolleyTrial::Timeout})
            {
                CheckHisuiBattle(*this, 8, hz, trial);
            }
        }
        for (const auto& guardian : onitaiji::kGuardians)
        {
            CheckCompanionBattle(*this, guardian.companion, "Orc");
            CheckCompanionBattle(*this, guardian.companion, "Rasetsumaru");
        }
    }

    void InitGame() override
    {
#if TOY_ENABLE_OPENGL
        // Automated smoke runs do not need a display refresh to advance.
        if (SDL_GL_GetCurrentContext())
        {
            GetRenderer()->SetVSync(false);
        }
#endif
        if (mCombatOnly)
        {
            return CheckCombatActions();
        }
        int count;
        if (std::ifstream(".workflow-profile") >> count)
        {
            return ProfileField(count);
        }
        for (auto role : {CharacterRole::None, CharacterRole::Player, CharacterRole::NPC,
                          CharacterRole::Enemy, CharacterRole::Companion})
        {
            for (bool melee : {false, true})
            {
                for (bool controls : {false, true})
                {
                    CheckRoleRoute(*this, writing, role, melee, controls);
                }
            }
        }
        CheckSceneRoutes(*this, writing);
        CheckCharacterRoutes(*this, writing);
        CheckCombatActions();
        for (int hz : {20, 60})
        {
            for (bool trail : {false, true})
            {
                CheckGroundFollow(*this, hz, "InumaruCompanion", trail);
                CheckGroundFollow(*this, hz, "SarukichiCompanion", trail);
                CheckGroundFollow(*this, hz, "InumaruCompanion", trail, true);
            }
            for (auto trial : {FollowTrial::Steep, FollowTrial::RaisedLeader, FollowTrial::Ledge, FollowTrial::Terrain, FollowTrial::Hover, FollowTrial::Rise, FollowTrial::Land,
                               FollowTrial::Forced, FollowTrial::Regroup})
            {
                CheckFlyingFollow(*this, hz, trial);
            }
            CheckFlyingFollow(*this, hz, FollowTrial::Blocked, 17.5f);
            for (float distance : {4.f, 8.f, 17.5f})
            {
                CheckFlyingFollow(*this, hz, FollowTrial::Glide, distance);
            }
        }
        CheckBossCombat(*this);
        CheckBossDecisions(*this);
        CheckSarukichi(*this);
        // Designer と本編が同じ探索・戦闘用の Lua を読み込むことを確認する。
        {
            BehaviorIndex index;
            index.Refresh(oni.Paths(), oni.CurrentEvents());
            auto momotaro = index.characters.at("Momotaro");
            CHECK(momotaro.stateGraph == "Momotaro" && index.Id(momotaro) == "Momotaro");
            auto graph = index.Effective(momotaro);
            CHECK(graph.states.front().implementation == "Lua");
            CHECK(graph.states.at(1).implementation == "Lua");
            const auto before = LuaEngine::LiveStates();
            auto resolver = rt::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(*GetAssetManager()), momotaro);
            rt::CharacterRuntime actor(this, ResolveCharacter(resolver, momotaro), {}, nullptr);
            CHECK(LuaEngine::LiveStates() == before + 2);
        }
        if (writing)
        {
            SaveCopies();
        }
        const auto hero = Open(oni, "TrialHero"), npc = Open(oni, "TrialGuide");
        for (const auto* data : {&hero, &npc})
        {
            std::ifstream file(data->id + ".expected");
            CHECK(file && CharacterJson(*data) == std::string(std::istreambuf_iterator<char>(file), {}));
        }
        if (writing)
        {
            CheckSharedModule(*this, npc, hero);
        }
        std::string previewState;
        const auto start = Clock::now();
        const auto luaBefore = LuaEngine::LiveStates();
        {
            BehaviorIndex graphs;
            graphs.Refresh(oni.Paths(), oni.CurrentEvents());
            const auto& graph = graphs.Effective(hero);
            RuntimePreview player(*this, oni, hero, graph, hero, Vector3(0,0,5));
            // 非アクティブな Battle も含め、Lua を選択した State ごとに VM を持つ。
            const auto luaCount = std::ranges::count_if(graph.states, [](const auto& state) {
                return state.implementation == "Lua";
            });
            CHECK(LuaEngine::LiveStates() == luaBefore + luaCount);
            RuntimePreview guide(*this, oni, npc, rt::ReadDefinition(oni.game / "KitGear/StateGraphs/TrialGuide.json"),
                                 hero, Vector3(0,0,5));
            CHECK(guide.Body().GetInt("visits") == -1);
            guide.Body().SetInt("visits", 10);
            CHECK(!guide.Body().GetInt("zero"));
            player.SetPaused(true);
            // HP満タンでは回復できないため、プレビューと実際の草原で同じ負傷状態にする。
            player.Body().SetInt("hp", 70);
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
            CHECK(guide.Machine().Current() == "Watch");
            auto fields = guide.InspectSelf();
            CHECK(std::ranges::find(fields, "state = Waiting") != fields.end());
            guide.MoveTarget(Vector3(0, 0, 2));
            guide.Update(.016f);
            fields = guide.InspectSelf();
            CHECK(std::ranges::find(fields, "state = Near") != fields.end());
            const auto visits = guide.Body().GetInt("visits");
            CHECK(visits && *visits > 10);
            CHECK(guide.Body().GetInt("zero") == 0);
            CHECK(npc.parameters.GetInt("visits") == -1);
            guide.Request(rt::Operation::Change, "Roam");
            guide.Update(.016f);
            CHECK(guide.Machine().Current() == "Roam");
            CHECK(guide.Body().GetInt("visits") >= visits);
        }
        CHECK(LuaEngine::LiveStates() == luaBefore);
        CheckSavedBehavior(*this, oni, writing);
        const fs::path trialPath = "Designer/StarRelay";
        if (writing)
        {
            CreateDesignerFixture(trialPath);
        }
        const Project trial{trialPath};
        Switch(trial);
        CheckSavedBehavior(*this, trial, writing);
        {
            const auto other = Open(trial, "Toby");
            CHECK(!rt::CharacterResolver::ForProject(game_entry::ProjectData(trial.game), other).registry.behaviors.contains("OniTaiji.Momotaro.Field"));
        }
        Switch(relay);
        const auto deliveryStart = Clock::now();
        CheckDelivery(*this);
        const auto deliveryTime = Clock::now() - deliveryStart;
        Switch(oni);
        CheckSavedBehavior(*this, oni, false);
        const auto back = rt::CharacterResolver::ForProject(game_entry::ProjectData(oni.game), hero).registry;
        CHECK(!back.behaviors.contains("StarRelay.Welcome"));
        CHECK(!back.conditions.contains("StarRelay.InDeliveryRange"));
        CHECK(Open(oni, hero.id) == hero);
        std::cout << "preview and project switch ms " << std::chrono::duration<double, std::milli>(Clock::now()-start-deliveryTime).count() << '\n';
        if (writing)
        {
            EditTrialField();
            return;
        }
        TrialField field;
        const auto init = Clock::now();
        field.Init({this});
        CHECK(field.guides == 1 && field.mPlayer && field.PlayerRuntime());
        const auto ready = Clock::now();
        for (int i = 0; i < 120; ++i)
        {
            field.Tick(1.f / 60);
        }
        std::cout << "Field init ms " << std::chrono::duration<double, std::milli>(ready-init).count()
                  << " mean Tick us " << std::chrono::duration<double, std::micro>(Clock::now()-ready).count()/120 << '\n';
        CHECK(field.fighters.size() == 4);
        for (int i = 0; i < 40; ++i)
        {
            GetActorManager()->Update(toy::SimulationStepSeconds, false);
        }
        field.Tick(toy::SimulationStepSeconds);
        for (auto& [id, agent] : field.fighters)
        {
            auto* actor = dynamic_cast<rt::CharacterRuntime*>(agent);
            CHECK(actor && actor->Machine().Elapsed() > 0 && actor->GetBehavior()->Diagnostic().empty());
        }
        field.PlayerRuntime()->GetBody().SetInt("hp", 70);
        field.ProcessInput(toy::InputState::FromPressed({toy::Button::L2, toy::Button::X}));
        const auto mp = field.PlayerRuntime()->Resource("MP").lock();
        CHECK(mp && mp->pool.Value() == 75);
        field.Tick(toy::SimulationStepSeconds);
        CHECK(field.PlayerRuntime()->Machine().Current() == previewState);
        CHECK(mp->pool.Value() > 75 && mp->pool.Value() < 76);
        CHECK(mp->cooldown.Progress() > 0);
        field.Unload();
    }
};
} // namespace

int CharacterWorkflow(bool writing, bool combatOnly)
{
    CHECK(combatOnly || fs::exists(".workflow-scratch"));
    Workflow app(writing);
    app.mCombatOnly = combatOnly;
    if (!app.Initialize())
    {
        return 1;
    }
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
