#include "RegisterActions.h"
#include "KitCharacter/Actions/Combat/HealAction.h"
#include "ActionFactories.h"
#include "KitCharacter/Actions/Combat/MeleeAction.h"

namespace toy::kit::runtime {

// 標準 Action の登録一覧。MakeXxxAction の実装は同じフォルダの XxxAction.cpp。
void RegisterCommonActions(CharacterRegistry& registry, const CharacterDesc& data)
{
    const int idle = data.ResolveMotions().idle;
    if (data.role == CharacterRole::NPC)
    {
        RegisterExitStage(registry, data);
    }
    registry.RegisterStandard(MakeWaitAction());
    registry.RegisterStandard(MakeIdleAction(idle));
    registry.RegisterStandard(MakePlayMotionAction(data));
    registry.RegisterStandard(MakeSetLightAction());
    registry.RegisterStandard(MakeFaceTargetAction());
    registry.RegisterStandard(MakePatrolAction());
    registry.RegisterStandard(MakeFleeAction(data));
    registry.RegisterStandard(MakeStrafeAction(data));
    registry.RegisterStandard(MakeRunToTargetAction(data));
    registry.RegisterStandard(MakeAdjustDistanceAction(data));
    registry.RegisterStandard(MakeWalkToOffsetAction(data));
    if (data.role != CharacterRole::None)
    {
        registry.RegisterStandard(MakeOrbitAction(data));
        registry.RegisterStandard(MakeMoveToAction(data));
        registry.RegisterStandard(MakeMoveToAction(data, true));
        if (std::ranges::none_of(data.actions, [](const auto& item)
        {
            return ActionId(item) == "ToyKit.Guard";
        }))
        {
            auto guard = MakeGuardAction(data, GuardDesc{});
            guard.id = "Guard";
            registry.RegisterStandard(std::move(guard));
        }
        if (std::ranges::none_of(data.actions, [](const auto& item)
        {
            return ActionId(item) == "ToyKit.Dodge";
        }))
        {
            auto dodge = MakeDodgeAction(data, DodgeDesc{});
            dodge.id = "Dodge";
            registry.RegisterStandard(std::move(dodge));
        }
    }
}

void CharacterRegistry::BindInteractions(std::weak_ptr<InteractionList> interactions)
{
    services["ToyKit.Interact"] = [interactions](Character& body, const ActionRequest&)
    {
        const auto items = interactions.lock();
        return items && items->TryInteract(&body);
    };
}

void RegisterPlayerActions(CharacterRegistry& registry, const CharacterDesc& data)
{
    ActionSpec interact{"Interact", "操作可能な最寄りの対象を調べる", {}};
    interact.playerOnly = true;
    interact.service = "ToyKit.Interact";
    registry.RegisterStandard(std::move(interact));
    if (data.combat && std::ranges::none_of(data.actions, [](const auto& item)
    {
        return ActionId(item) == "ToyKit.Melee";
    }))
    {
        registry.RegisterStandard(MakeMeleeAction(data));
    }
    registry.RegisterStandard(MakeLockTargetAction());
    registry.RegisterStandard(MakeSelectTargetAction());
    registry.RegisterStandard(MakeReleaseTargetAction());
    const auto motions = data.ResolveMotions();
    registry.RegisterStandard(MakeMoveAction(motions, data.ResolvePlayer()));
    registry.RegisterStandard(MakeJumpAction(motions));
}

void RegisterCombatActions(CharacterRegistry& registry, const CharacterDesc& data)
{
    RegisterExitStage(registry, data);
    if (data.role == CharacterRole::Companion)
    {
        registry.RegisterStandard(MakeFollowLeaderAction(data));
    }
    if (data.flight)
    {
        const auto settings = *data.flight;
        const auto clips = data.ResolveMotions();
        registry.RegisterStandard({"TakeOff", "地表から指定高度へ上昇する",
            [settings, clip = clips.takeOff](Character& body, const ActionRequest&)
            {
                auto* gravity = body.Gravity();
                if (!gravity || !gravity->BeginAltitudeControl(settings.height, settings.riseSpeed, settings.fallSpeed))
                {
                    return false;
                }
                body.PlayAnimation(clip);
                return true;
            }, false, false, {}, false, {{"Movement"}}});
        registry.RegisterStandard({"Land", "足元の支持面まで降下する",
            [clip = clips.land](Character& body, const ActionRequest&)
            {
                if (!body.Gravity() || !body.Gravity()->IsAltitudeControlled())
                {
                    return false;
                }
                body.Gravity()->BeginLanding();
                body.PlayAnimation(clip);
                return true;
            }, false, false, {}, false, {{"Movement"}}});
        auto airborne = data;
        airborne.motions.combatObserve = clips.hover;
        airborne.motions.strafe = clips.glide;
        auto hover = MakeObserveAction(airborne);
        hover.id = "Hover";
        hover.description = "滞空しながら対象へ向き直る";
        hover.canStart = [](const Character& body, const ActionRequest&)
        {
            return body.Gravity() && body.Gravity()->AtAltitude();
        };
        registry.RegisterStandard(std::move(hover));
        auto glide = MakeStrafeAction(airborne, true);
        glide.id = "Glide";
        glide.description = "高度を維持して横へ滑空する";
        glide.canStart = [](const Character& body, const ActionRequest&)
        {
            return body.Gravity() && body.Gravity()->IsAltitudeControlled() && !body.Gravity()->IsLanding();
        };
        registry.RegisterStandard(std::move(glide));
    }
    registry.RegisterStandard(MakeChaseAction(data));
    registry.RegisterStandard(MakeRetreatAction(data));
    registry.RegisterStandard(MakeAlertAction(data));
    registry.RegisterStandard(MakeObserveAction(data));
    registry.RegisterStandard(MakeReturnHomeAction(data));
    registry.RegisterStandard(MakeMeleeAction(data));
}

// 宣言と個体ごとの状態を分ける。参照型は提供元の登録完了後に解決する。
void CharacterRegistry::RegisterBindings(const CharacterDesc& data)
{
    for (const auto& binding : data.actions)
    {
        if (const auto* cast = std::get_if<CastDesc>(&binding))
        {
            RegisterCast(*this, data, *cast);
        }
        else if (const auto* guard = std::get_if<GuardDesc>(&binding))
        {
            RegisterAction(MakeGuardAction(data, *guard));
        }
        else if (const auto* dodge = std::get_if<DodgeDesc>(&binding))
        {
            RegisterAction(MakeDodgeAction(data, *dodge));
        }
        else if (const auto* rush = std::get_if<RushDesc>(&binding))
        {
            RegisterRush(*this, *rush, data.ResolveMotions().chase);
        }
        else if (const auto* shot = std::get_if<ProjectileAttackDesc>(&binding))
        {
            RegisterProjectileAttack(*this, *shot);
            RegisterAimActions(*this, *shot);
        }
        else if (const auto* heal = std::get_if<CombatHealDesc>(&binding))
        {
            RegisterAction(MakeCombatHeal(data, *heal));
        }
        else if (const auto* area = std::get_if<AreaAttackDesc>(&binding))
        {
            RegisterAction(MakeAreaAttack(data, *area));
        }
        else if (const auto* effect = std::get_if<ApplyEffectDesc>(&binding))
        {
            ActionSpec spec{effect->id, effect->description.empty() ? effect->effect : effect->description, {}};
            spec.source = ActionSource::Character;
            spec.preset = "ApplyEffect";
            spec.playerOnly = true;
            spec.service = effect->effect;
            RegisterAction(std::move(spec));
        }
        else if (const auto* play = std::get_if<PlayMotionDesc>(&binding))
        {
            RegisterAction(MakeFixedPlayMotion(data, *play));
        }
        else if (const auto* leap = std::get_if<LeapAttackDesc>(&binding))
        {
            RegisterAction(MakeLeapAttack(data, *leap, onLeapWarning));
        }
        else if (const auto* melee = std::get_if<WindowMeleeDesc>(&binding))
        {
            RegisterAction(MakeWindowMeleeAction(data, *melee));
        }
        else if (const auto* skill = std::get_if<SkillDesc>(&binding))
        {
            if (data.role != CharacterRole::Player || (skill->type == SkillType::Melee && !data.combat))
            {
                continue;
            }
            ActionSpec spec{skill->id, skill->type == SkillType::Heal ? "回復" :
                skill->type == SkillType::Melee ? "近接攻撃" : "飛翔体を発射", {}};
            spec.source = ActionSource::Character;
            spec.preset = ActionPreset(binding);
            spec.playerOnly = skill->id != "ToyKit.Melee";
            spec.catalogOngoing = true;
            spec.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
            RegisterAction(std::move(spec));
        }
    }
    for (const auto& ref : data.ActionsOf<PresetActionDesc>())
    {
        RegisterBinding(ref.id, ref.preset);
    }
}

} // namespace toy::kit::runtime
