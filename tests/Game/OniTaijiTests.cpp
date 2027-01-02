#include "KitWorld/Particle/ParticleJson.h"
#include "KitGameplay/Projectile/ProjectileJson.h"
#include "ToyLib.h"
#include "KitScenario/Phase/PhaseJson.h"
#include "KitScenario/Phase/PhaseController.h"
#include "KitEvent/EventDocument.h"
#include "KitCore/Save/SaveSlot.h"
#include <chrono>
#include <algorithm>
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/Behavior/StateGraphJson.h"
#include "KitCharacter/Asset/CharacterAsset.h"
#include "KitCharacter/Behavior/BehaviorJson.h"
#include "../../Game/ProjectData.h"
#include "TestSupport.h"
#include "KitCharacter/Behavior/StateMachinePresets.h"
#include "../../Game/OniTaiji/Entry.h"

namespace tests {
static void CheckKanabo(toy::AssetManager& assets)
{
    toy::Application app;
    toy::Actor boss(&app);
    boss.SetScale(1.5f);
    boss.SetPosition(Vector3(3, 0, 1));
    auto mesh = assets.GetMesh(toy::Mount::Assets, "Rasetsumaru/Rasetsumaru.gltf");
    CHECK(mesh);
    toy::kit::CharacterDesc definition;
    definition.combat.emplace().hitboxes.front().bone = "Kanabo";
    CHECK(toy::kit::character::ColliderModelIssue(definition, *mesh).empty());
    definition.hurtboxes.front().bone = "UnknownPart";
    CHECK(!toy::kit::character::ColliderModelIssue(definition, *mesh).empty());
    definition.hurtboxes.front().bone = "Head";
    definition.combat->windows.push_back({999, 0.f, 1.f, {"attack"}});
    CHECK(!toy::kit::character::ColliderModelIssue(definition, *mesh).empty());
    toy::AnimationPlayer animation(mesh);
    animation.Play(3); // Sweep
    auto* weapon = boss.CreateComponent<toy::ColliderComponent>();
    weapon->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-.1f, 0, -.1f), Vector3(.1f, 2, .1f));
    weapon->SetBoxWorldProvider([&](Matrix4& world)
    {
        if (!mesh->BoneTransform("Kanabo", animation.Palette(), world))
        {
            return false;
        }
        world *= boss.GetWorldTransform();
        return true;
    });
    Vector3 start;
    bool moved{};
    for (int frame = 0; frame < 60; ++frame)
    {
        animation.Update(1.f / 60);
        app.GetPhysWorld()->Step();
        Matrix4 bone;
        CHECK(weapon->GetEnabled() && mesh->BoneTransform("Kanabo", animation.Palette(), bone));
        const auto center = weapon->GetCenterPosition();
        CHECK((center - (Vector3::Transform(Vector3::UnitY, bone) * boss.GetScale() + boss.GetPosition())).LengthSq() < 1.e-6f);
        if (frame == 0)
        {
            start = center;
        }
        moved |= (center - start).LengthSq() > .01f;
    }
    CHECK(moved);
}

void RunOniTaijiTests()
{
    const auto game = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji";
    const auto events = toy::kit::ProjectEvents(game_entry::ProjectData(game));
    const auto slot = std::filesystem::temp_directory_path() /
        ("OniRegions_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
    std::array order{0, 1, 2};
    do
    {
        onitaiji::StoryProgress story;
        for (int index : order)
        {
            const auto& guardian = onitaiji::kGuardians[index];
            toy::kit::PhaseController phases;
            phases.Start(toy::kit::ReadPhases(game / "KitGear/Scenes" / guardian.region / "Phases.json"),
                         "Revisit", events.ProgressUpdates());
            phases.SetProgressValue("PurifiedRegions", story.PurifiedCount());
            CHECK(story.Purify(guardian.id));
            const bool last = index == order.back();
            CHECK(phases.HandleEvent({.name = "OniTaiji.RegionPurified"}) == last);
            CHECK(phases.Current() == (last ? "PeachResonance" : "Revisit"));
            CHECK(phases.ProgressValue("PurifiedRegions") == story.PurifiedCount());
            toy::kit::WriteSave(slot, {story.Snapshot(guardian.region), {}});
            story.Clear();
            CHECK(story.Restore(toy::kit::ReadSave(slot).progress));
            std::filesystem::remove(slot);
            CHECK(!story.Purify(guardian.id));
            CHECK(story.PurifiedCount() == phases.ProgressValue("PurifiedRegions"));
        }
    } while (std::next_permutation(order.begin(), order.end()));

    const auto island = toy::kit::ReadPhases((game / "KitGear/Scenes/Onigashima/Phases.json").string());
    CHECK(toy::kit::ParsePhases(toy::kit::PhasesJson(island)) == island);
    const auto& rupture = island.phases.at("IslandAltarRupture");
    CHECK(rupture.weather == toy::WeatherType::STORM && rupture.weatherFadeSec == 5.f);
    const auto& mercy = island.phases.at("IslandAltarMercyRaise");
    CHECK(!mercy.weather && mercy.weatherFadeSec == 10.f);
    toy::AssetManager assets;
    game_entry::ProjectData::Mount(assets, game);
    CheckKanabo(assets);
    onitaiji::StoryProgress progress;
    auto& recruits = progress.Recruits();
    for (const auto& guardian : onitaiji::kGuardians)
    {
        CHECK(progress.RecordPeach(guardian.id));
        CHECK(!progress.RecordPeach(guardian.id));
        CHECK(!recruits.Has(guardian.id));
        CHECK(recruits.Recruit(guardian.id));
        CHECK(!recruits.Recruit(guardian.id));
        CHECK(recruits.Accompanies(guardian.id, "Onigashima"));
        CHECK(!recruits.Accompanies(guardian.id, guardian.region));
    }
    for (const std::string id : {"Feather", "HisuiBossFeather"})
    {
        using namespace toy::kit;
        const auto shot = ReadProjectile(game / "KitGear/Projectiles" / (id + ".json"));
        const auto effect = ReadParticle(game / "KitGear/Particles" / (id + ".json"));
        CHECK(shot.particle == id);
        CHECK(ProjectileJson(ParseProjectile(ProjectileJson(shot))) == ProjectileJson(shot));
        CHECK(ParticleJson(ParseParticle(ParticleJson(effect))) == ParticleJson(effect));
    }
    using onitaiji::Guardian;
    CHECK(recruits.Accompanies(Guardian::Inumaru, "Snow"));
    CHECK(recruits.Accompanies(Guardian::Inumaru, "Mountain"));
    CHECK(recruits.Accompanies(Guardian::Hisui, "Mountain"));
    CHECK(!recruits.Accompanies(Guardian::Sarukichi, "Snow"));
    CHECK(!recruits.Accompanies(Guardian::Hisui, "Field"));
    CHECK(progress.HasAllPeaches());
    progress.Clear();
    CHECK(!progress.HasPeach(Guardian::Inumaru));
    CHECK(!recruits.Accompanies(Guardian::Inumaru, "Snow"));
    // Designer に提示する全候補が実際の役割で初期化できることを確認する。
    for (const auto* name : {"Momotaro", "Master", "Orc", "Ninja"})
    {
        const auto actor = toy::kit::character::ReadCharacter(game / "KitGear/Characters" / (std::string(name) + ".json"));
        const auto kitResolver = toy::kit::runtime::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), actor);
        auto& kit = kitResolver.registry;
        const auto designer = toy::kit::runtime::CharacterResolver::ForProject(game_entry::ProjectData(game), actor).registry;
        CHECK(kit.status.read && kit.status.read == designer.status.read);
        CHECK(kit.status.initialize && kit.status.initialize == designer.status.initialize);
        const auto status = kit.status.read(actor.parameters);
        if (actor.id == "Master")
        {
            CHECK(!status);
        }
        else
        {
            CHECK(status && status->maxHp == (actor.id == "Orc" ? 50 : 100));
            CHECK(status->hp == status->maxHp && !status->defeated);
            CHECK(status->despawnOnDeath == (actor.id != "Ninja"));
            auto values = actor.parameters;
            values.SetInt("hp", 0);
            CHECK(designer.status.read(values)->defeated);
        }
        std::set<std::string> choices;
        for (const auto& preset : toy::kit::StateMachinePresets())
        {
            if (!preset.Supports(actor.role))
            {
                continue;
            }
            CHECK(choices.insert(preset.name).second);
            auto graph = preset.build(kit.GraphId(actor));
            ValidateCharacterGraph(kit, actor, graph);
            for (const auto& row : graph.states)
            {
                CHECK(ResolveBehavior(kitResolver, row, actor.id)->PrepareEnter().empty());
            }
            graph.states.clear();
            CHECK(!preset.build(kit.GraphId(actor)).states.empty());
        }
        CHECK(choices.contains("Empty") && choices.contains("Idle"));
        CHECK(choices.size() == (actor.id == "Orc" ? 4 : 3));
    }
    for (const std::string id : {"Inumaru", "Sarukichi", "Hisui", "Rasetsumaru",
                                 "InumaruCompanion", "SarukichiCompanion", "HisuiCompanion"})
    {
        const auto actor = toy::kit::character::ReadCharacter(game / "KitGear/Characters" / (id + ".json"));
        using Role = decltype(actor.role);
        CHECK(actor.id == id && actor.stateGraph == id);
        CHECK(actor.flight.has_value() == (id == "Hisui" || id == "HisuiCompanion"));
        const auto saved = toy::kit::character::ParseCharacter(toy::kit::character::CharacterJson(actor));
        CHECK(saved.actions == actor.actions);
        CHECK((actor.FindAction<toy::kit::RushDesc>() != nullptr) == id.starts_with("Inumaru"));
        CHECK((actor.FindAction<toy::kit::ProjectileAttackDesc>() != nullptr) == id.starts_with("Hisui"));
        if (actor.FindAction<toy::kit::RushDesc>())
        {
            CHECK(actor.FindAction<toy::kit::RushDesc>()->tracking == (id == "Inumaru"));
            CHECK(actor.FindAction<toy::kit::RushDesc>()->knockback.enabled == (id == "Inumaru"));
        }
        if (id.starts_with("Sarukichi") || id == "Rasetsumaru")
        {
            const bool boss = id == "Rasetsumaru";
            const auto model = assets.GetMesh(toy::Mount::Assets, boss ? "Rasetsumaru/Rasetsumaru.gltf" : "Sarukichi/Sarukichi.gltf");
            CHECK(model && actor.actions.size() == (boss ? 5 : id == "SarukichiCompanion" ? 2 : 3));
            const auto clips = toy::kit::character::ResolveMotionClips(actor);
            toy::kit::runtime::CharacterRegistry standard;
            standard.Standard(actor);
            for (const auto& melee : actor.ActionsOf<toy::kit::WindowMeleeDesc>())
            {
                const auto& spec = standard.actions.at(melee.id);
                CHECK(spec.preset == "Melee" && spec.create && spec.policy.cancelOnDamage);
                const int clip = clips.at(melee.motion);
                CHECK(melee.id == "OniTaiji." + model->GetAnimationClips().at(clip).mName);
                CHECK(std::ranges::count(actor.combat->windows, clip, &toy::kit::HitWindow::clip) == (clip == (boss ? 6 : 3) ? 3 : 1));
                CHECK(melee.approach.has_value() == (melee.id == "OniTaiji.Overhead"));
            }
            CHECK(standard.actions.contains("OniTaiji.TripleThrust") == !boss);
            CHECK(standard.actions.contains("OniTaiji.SpinSweep") == !boss);
            CHECK(standard.actions.contains("OniTaiji.Overhead") == (id == "Sarukichi"));
            CHECK(standard.actions.contains("OniTaiji.Sweep") == boss);
            CHECK(standard.actions.contains("OniTaiji.OverheadSmash") == boss);
            CHECK(standard.actions.contains("OniTaiji.FuryCombo") == boss);
            CHECK(standard.actions.contains("OniTaiji.LeapSmash") == boss);
            CHECK(standard.actions.contains("OniTaiji.Roar") == boss);
            if (boss)
            {
                const auto* roar = actor.FindAction<toy::kit::PlayMotionDesc>();
                CHECK(roar && roar->id == "OniTaiji.Roar" && clips.at(roar->motion) == 5);
                CHECK(std::holds_alternative<toy::kit::TargetedMotion>(roar->mode));
                CHECK(model->GetAnimationClips().at(5).mName == "Roar");
                CHECK(standard.actions.at(roar->id).preset == "PlayMotion");
                const auto* leap = actor.FindAction<toy::kit::LeapAttackDesc>();
                CHECK(leap && leap->startRange == 7.f && clips.at(leap->motion) == 8);
                CHECK(model->GetAnimationClips().at(8).mName == "LeapSmash");
                CHECK(standard.actions.at(leap->id).preset == "LeapAttack");
                CHECK(leap->approach.stopDistance == 4.f && leap->approach.maxDistance == 3.f &&
                      leap->approach.returnRatio == 0.f);
            }
            auto broken = actor;
            broken.FindAction<toy::kit::WindowMeleeDesc>()->motion = "idle";
            CHECK(!toy::kit::character::ValidMotions(broken, 13));
        }
        if (actor.flight)
        {
            const auto model = assets.GetMesh(toy::Mount::Assets, "Hisui/Hisui.gltf");
            CHECK(model && actor.motions.chase == 1);
            using namespace toy::kit::character;
            CHECK(saved.flight == actor.flight);
            CHECK(actor.FindAction<toy::kit::ProjectileAttackDesc>()->count == 3 && actor.FindAction<toy::kit::ProjectileAttackDesc>()->airborne);
            CHECK(actor.FindAction<toy::kit::ProjectileAttackDesc>()->lockDirection == (id == "Hisui"));
            CHECK(actor.invulnerableDuringAttack == (id == "Hisui"));
            const auto& clips = model->GetAnimationClips();
            CHECK(clips.at(3).mName == "Hover" && clips.at(actor.ResolveMotions().projectileAttack).mName == "FeatherVolley");
            CHECK(clips.at(actor.ResolveMotions().takeOff).mName == "TakeOffInPlace");
            CHECK(clips.at(actor.ResolveMotions().hover).mName == "HoverInPlace");
            CHECK(clips.at(actor.ResolveMotions().glide).mName == "GlideInPlace");
            CHECK(clips.at(actor.ResolveMotions().land).mName == "LandInPlace");
        }
        CHECK(actor.role == (id.ends_with("Companion") ? Role::Companion : Role::Enemy));
        const auto graph = toy::kit::runtime::ReadDefinition(game / "KitGear/StateGraphs" / (id + ".json"));
        ValidateCharacterGraph(toy::kit::runtime::CharacterResolver::ForProject(game_entry::ProjectData(game), actor).registry, actor, graph);
    }
    struct Swimmer final : toy::kit::PlayerStateMachine
    {
        void Configure() override
        {
            State("Field").Behavior("ToyKit.Idle").On("EnterWater", "Swim");
            State("Swim").Lua("Game.Swim").On("LeaveWater", "Field");
        }
    };
    const auto swimmer = Swimmer{}.Build("Swimmer");
    CHECK(swimmer.states.size() == 5 && swimmer.transitions.size() == 7);
    CHECK(swimmer.states.front().behavior == "ToyKit.Idle" && swimmer.states.back().implementation == "Lua");

    const auto player = toy::kit::character::ReadCharacter(game / "KitGear/Characters/Momotaro.json");
    const auto registry = toy::kit::runtime::CharacterResolver::ForProject(game_entry::ProjectData(game), player).registry;
    const auto motions = player.ResolveMotions();
    CHECK(motions.idle == 16 && motions.battleIdle == 17);
    const auto rules = toy::kit::character::ResolveMotionTransitions(player);
    CHECK(rules.size() == 2 && rules[0].from == 16 && rules[0].to == 17 && rules[0].blendSec == .45f);
    CHECK(rules[1].from == 17 && rules[1].to == 16 && rules[1].blendSec == .65f);
    CHECK(motions.run == 11 && motions.lockOnMove == 19 && motions.jump == 4);
    CHECK(motions.attack == 13 && motions.hitReact == 2 && motions.death == 0);
    CHECK(motions.shoot == 15 && motions.cast == 14);
    auto edited = player;
    for (auto& binding : edited.actions)
    {
        auto& skill = std::get<toy::kit::SkillDesc>(binding);
        if (skill.id == "ToyKit.FireProjectile")
        {
            CHECK(skill.motion == "shoot");
        }
        if (skill.id == "OniTaiji.Momotaro.Heal")
        {
            CHECK(skill.motion == "cast");
            skill.motion = "healPose";
        }
    }
    CHECK(!toy::kit::character::ValidMotions(edited, 23));
    edited.motions.custom["healPose"] = 0;
    const auto restored = toy::kit::character::ParseCharacter(toy::kit::character::CharacterJson(edited));
    CHECK(toy::kit::character::ValidMotions(restored, 23));
    CHECK(toy::kit::character::ResolveMotionClips(restored).at("healPose") == 0);
    CHECK(player.stateGraph == "Momotaro" && !registry.nativeGraphs.contains(player.id));
    const auto graph = toy::kit::runtime::ReadDefinition(game / "KitGear/StateGraphs/Momotaro.json");
    ValidateCharacterGraph(registry, player, graph);
    CHECK(graph.initial == "Field" && graph.states.size() == 4);
    CHECK(graph.transitions.front().operation == toy::kit::runtime::Operation::Reset);
    CHECK(graph.transitions.at(2).operation == toy::kit::runtime::Operation::Pop);
    // Designer が先に取得した登録内容と、ゲーム起動後の登録内容が一致する。
    CHECK(!registry.offline && registry.actions.contains("ToyKit.Melee"));
    CHECK(!registry.actions.contains("StarRelay.Magnet"));
    const auto& melee = registry.actions.at("ToyKit.Melee");
    CHECK(melee.Ongoing() && melee.policy.cancelOnDamage && !melee.policy.interruptible);
    CHECK(melee.policy.channels.contains("Movement") && melee.policy.channels.contains("UpperBody"));
    auto peaceful = player;
    peaceful.combat.reset();
    toy::kit::runtime::CharacterRegistry unarmed;
    unarmed.Standard(peaceful);
    CHECK(!unarmed.actions.contains("ToyKit.Melee"));
    const auto before = CharacterAPIJson(registry, "OniTaiji");
    {
        game_entry::OniTaiji::Application gameApp;
        CHECK(gameApp.GetAssetManager()->ResolvePath(toy::Mount::Definitions, "GameFlow.json")
              == "Game/OniTaiji/KitGear/GameFlow.json");
    }
    CHECK(CharacterAPIJson(toy::kit::runtime::CharacterResolver::ForProject(game_entry::ProjectData(game), player).registry, "OniTaiji") == before);

    for (const std::string id : {"Momotaro", "Cactoro", "Bunny"})
    {
        const auto actor = toy::kit::character::ReadCharacter(game / "KitGear/Characters" / (id + ".json"));
        const auto runtimeResolver = toy::kit::runtime::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), actor);
        auto& runtime = runtimeResolver.registry;
        const auto designerResolver = toy::kit::runtime::CharacterResolver::ForProject(game_entry::ProjectData(game), actor);
        auto& designer = designerResolver.registry;
        CHECK(actor.stateGraph == id && runtime.GraphId(actor) == id && designer.GraphId(actor) == id);
        CHECK(!runtime.nativeGraphs.contains(id) && !designer.nativeGraphs.contains(id));
        const auto definition = toy::kit::runtime::ReadDefinition(game / "KitGear/StateGraphs" / (id + ".json"));
        ValidateCharacterGraph(runtime, actor, definition);
        ValidateCharacterGraph(designer, actor, definition);
        for (const auto& row : definition.states)
        {
            const bool playerDialogue = id == "Momotaro" && row.id == "Dialogue";
            if (playerDialogue)
            {
                CHECK(row.behavior == "ToyKit.Idle");
            }
            if (row.behavior == "ToyKit.Inactive") continue;
            CHECK(row.implementation == ((playerDialogue || row.behavior == "ToyKit.ExitStage") ? "C++" : "Lua"));
            CHECK(ResolveBehavior(runtimeResolver, row, id)->PrepareEnter().empty());
            CHECK(ResolveBehavior(designerResolver, row, id)->PrepareEnter().empty());
        }
    }
}
} // namespace tests
