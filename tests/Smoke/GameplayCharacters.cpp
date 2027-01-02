#include "GameplaySmoke.h"
#include "../../ToyLib/src/Input/InputBindings.h"
#include "GameplayPreview.h"
#include "CharacterRendering.h"
#if TOY_ENABLE_OPENGL
#include "glad/glad.h"
#include "Render/GL/GLTextureGPU.h"
#endif
#include "KitCharacter/Behavior/StateGraphJson.h"
#include "KitCharacter/Asset/CharacterAsset.h"
#include "Engine/Core/Application.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "KitUI/HUD/HudJson.h"
#include "../../Game/ProjectData.h"
#include <fstream>
#include "KitCharacter/Module/CharacterModule.h"
#include "KitGameplay/TargetSelector.h"
#include "TestBody.h"
#include "ToyKit.h"
#include "KitCharacter/Actions/Combat/AttackAction.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/Behavior/CombatSettings.h"
#include "KitGameplay/Spawn/Spawner.h"
#include "KitScene/CastActor.h"
#include <iostream>
#include <limits>
#include "Physics/PhysWorld.h"
#include "ToyLib.h"
#include "../../ToyKitGear/Apps/CharacterDesigner/RuntimePreview.h"
#include "../../ToyKitGear/Apps/CharacterDesigner/BehaviorDesigner.h"
#include "../../ToyKitGear/Apps/CharacterDesigner/AppearancePanel.h"
#include "Physics/BoundingVolumeComponent.h"

namespace
{
using namespace toy::kit;
using gameplay::DrawPreview;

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
    const auto heal = toy::InputState::FromPressed({toy::Button::L2, toy::Button::South});
    const auto fire = toy::InputState::FromPressed({toy::Button::L2, toy::Button::North});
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
    first.ProcessInput(toy::InputState::FromPressed({toy::Button::L2, toy::Button::East}));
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
static toy::InputState FireInput(bool holdNorth)
{
    // L2 を押した次のフレームで North を押す。
    toy::detail::InputBindings bindings;
    CHECK(bindings.Configure({{"buttons", {
        {"L2", {{"keyboard", {"LeftShift"}}}},
        {"North", {{"keyboard", {"V"}}}}
    }}}));
    auto held = toy::InputState{}.WithKeyPressed(toy::Key::LeftShift);
    bindings.Apply(held);
    held = held.WithKeyPressed(toy::Key::V);
    bindings.Apply(held);
    if (holdNorth)
    {
        bindings.Apply(held);
    }
    return held;
}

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
    // ロック中の標準操作は Cancel → L2 → 左右の優先順。Momotaro では L2 を技の修飾に使う。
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
        CHECK(body.TryLockOnTarget());
        control->Input(ctx, toy::InputState::FromPressed({Button::East}));
        CHECK(requests.empty() && body.IsTargetLocked());
        control->Input(ctx, toy::InputState::FromPressed({Button::Cancel, Button::South, Button::L2, Button::R1}));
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
        compare({Button::South}, {"ToyKit.Move"});
        compare({Button::West}, {"ToyKit.Move", "ToyKit.Jump"});
        compare({Button::L2, Button::West}, {"ToyKit.Move", "ToyKit.Jump"});
        compare({Button::L2, Button::South}, {"ToyKit.Move", "OniTaiji.Momotaro.Heal"});
        compare({Button::North}, {"ToyKit.Move"});
        compare({Button::West, Button::R1}, {"ToyKit.Move", "ToyKit.Jump", "ToyKit.SelectTarget"});
        compare({Button::West, Button::L1, Button::R1}, {"ToyKit.Move", "ToyKit.Jump", "ToyKit.SelectTarget"});
        compare({Button::East, Button::Confirm}, {"ToyKit.Move"});
        compare({Button::South, Button::Cancel}, {"ToyKit.Move", "ToyKit.ReleaseTarget"});
        compare({Button::Cancel}, {"ToyKit.Move", "ToyKit.ReleaseTarget"});
        compare({Button::L2}, {"ToyKit.Move"});
        compare({Button::L1, Button::Cancel}, {"ToyKit.Move", "ToyKit.SelectTarget", "ToyKit.ReleaseTarget"});
        compare({Button::L2, Button::South, Button::East, Button::North}, {"ToyKit.Move", "OniTaiji.Momotaro.Heal"});
        compare({Button::L2, Button::East, Button::North}, {"ToyKit.Move", "ToyKit.Melee"});
        compare({Button::L2, Button::North}, {"ToyKit.Move", "ToyKit.FireProjectile"});
        const auto held = FireInput(false);
        CHECK(held.State(Button::L2) == toy::ButtonState::Held && held.Pressed(Button::North));
        log.clear();
        script->Input(ctx, held);
        CHECK(log.size() == 2 && log.back().first == "ToyKit.FireProjectile");
        const auto continued = FireInput(true);
        CHECK(continued.State(Button::North) == toy::ButtonState::Held);
        log.clear();
        script->Input(ctx, continued);
        CHECK(script->Diagnostic().empty() && log.size() == 1 && log.front().first == "ToyKit.Move");
        compare({Button::L1, Button::L2, Button::East}, {"ToyKit.Move", "ToyKit.SelectTarget", "ToyKit.Melee"});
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
    if (!draft)
    {
        CheckPlayerInputRequests(*app.GetAssetManager(), test.Body(), momotaro);
    }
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
    const auto fire = FireInput(false);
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
    test.ProcessInput(toy::InputState::FromPressed({toy::Button::L1, toy::Button::L2, toy::Button::East}));
    CHECK(test.Body().IsTargetLocked() && test.Body().IsAttacking());
    test.Body().StartHitStop(.01f);
    CHECK(test.Body().IsHitStopping());
    test.ProcessInput(toy::InputState::FromPressed({toy::Button::Cancel}));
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
    const auto slash = toy::InputState::FromPressed({toy::Button::L2, toy::Button::East});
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
} // namespace

void gameplay::CheckCharacters(toy::Application& app)
{
    CheckPlayerSkills(app);
    app.GetActorManager()->Finalize();
    CheckPlayerDesigner(app, false);
    app.GetActorManager()->Finalize();
    CheckPlayerDesigner(app, true);
    app.GetActorManager()->Finalize();
    CheckStatusTraits(app);
    app.GetActorManager()->Finalize();
    CheckSceneCombatUpdates(app);
    app.GetActorManager()->Finalize();
    CheckFighters(app);
    app.GetActorManager()->Finalize();
    CheckCombatPresets(app);
    app.GetActorManager()->Finalize();
    CheckRuntimeNPC(app);
    app.GetActorManager()->Finalize();
    app.GetActorManager()->Finalize();
}
