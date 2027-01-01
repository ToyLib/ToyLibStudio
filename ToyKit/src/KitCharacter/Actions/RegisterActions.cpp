#include "RegisterActions.h"
#include "ActionFactories.h"
#include "KitCharacter/Actions/AttackAction.h"

namespace toy::kit::runtime {

// 標準 Action の登録一覧。MakeXxxAction の実装は同じフォルダの XxxAction.cpp。
void RegisterCommonActions(CharacterRegistry& registry, const CharacterDesc& data)
{
    const int idle = data.ResolveMotions().idle;
    if (data.role == CharacterRole::NPC)
    {
        RegisterExitStage(registry, data);
    }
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
}

void RegisterPlayerActions(CharacterRegistry& registry, const CharacterDesc& data)
{
    if (data.combat)
    {
        registry.RegisterStandard(MakeMeleeAction(data));
    }
    registry.RegisterStandard(MakeLockTargetAction());
    registry.RegisterStandard(MakeSelectTargetAction());
    registry.RegisterStandard(MakeReleaseTargetAction());
    const auto motions = data.ResolveMotions();
    registry.RegisterStandard(MakeMoveAction(motions));
    registry.RegisterStandard(MakeJumpAction(motions));
}

void RegisterCombatActions(CharacterRegistry& registry, const CharacterDesc& data)
{
    RegisterExitStage(registry, data);
    if (data.role == CharacterRole::Companion)
    {
        registry.RegisterStandard(MakeFollowLeaderAction(data));
    }
    if (data.rush)
    {
        RegisterRush(registry, *data.rush, data.ResolveMotions().chase);
    }
    if (data.projectileAttack)
    {
        RegisterProjectileAttack(registry, *data.projectileAttack);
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
    if (data.projectileAttack)
    {
        RegisterAimActions(registry, *data.projectileAttack);
    }
}

// Lua からの依存を検証する前に公開する。実行インスタンスは個体の生成時に結び付ける。
void CharacterRegistry::RegisterSkills(const CharacterDesc& data)
{
    if (data.role != CharacterRole::Player)
    {
        return;
    }
    for (const auto& skill : data.actions)
    {
        if (skill.id == "ToyKit.Melee")
        {
            continue; // 標準アクションの演出だけを差し替える
        }
        ActionSpec spec{skill.id, skill.type == SkillType::Heal ? "回復" :
            skill.type == SkillType::Melee ? "近接攻撃" : "飛翔体を発射", {}};
        spec.source = ActionSource::Character;
        spec.preset = skill.type == SkillType::Heal ? "Heal" :
            skill.type == SkillType::Melee ? "Melee" : "FireProjectile";
        spec.playerOnly = true;
        spec.catalogOngoing = true;
        spec.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
        RegisterAction(std::move(spec));
    }
}

} // namespace toy::kit::runtime
