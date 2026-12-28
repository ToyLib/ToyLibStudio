#include "RegisterActions.h"
#include "ActionFactories.h"
#include "KitCharacter/Actions/AttackAction.h"

namespace toy::kit::runtime {

// 標準 Action の登録一覧。MakeXxxAction の実装は同じフォルダの XxxAction.cpp。
void RegisterCommonActions(CharacterRegistry& registry, const CharacterDesc& data)
{
    const int idle = data.role == CharacterRole::Player ? data.ResolvePlayerMotions().idle : data.motions.idle;
    if (data.role == CharacterRole::NPC)
    {
        RegisterExitStage(registry, data);
    }
    registry.RegisterAction(MakeIdleAction(idle));
    registry.RegisterAction(MakePlayMotionAction(data));
    registry.RegisterAction(MakeSetLightAction());
    registry.RegisterAction(MakeFaceTargetAction());
    registry.RegisterAction(MakePatrolAction());
    registry.RegisterAction(MakeFleeAction(data));
    registry.RegisterAction(MakeStrafeAction(data));
    registry.RegisterAction(MakeRunToTargetAction(data));
    registry.RegisterAction(MakeAdjustDistanceAction(data));
    registry.RegisterAction(MakeWalkToOffsetAction(data));
}

void RegisterPlayerActions(CharacterRegistry& registry, const CharacterDesc& data)
{
    if (data.combat)
    {
        registry.RegisterAction(MakeMeleeAction(data));
    }
    registry.RegisterAction(MakeLockTargetAction());
    registry.RegisterAction(MakeSelectTargetAction());
    registry.RegisterAction(MakeReleaseTargetAction());
    const auto motions = data.ResolvePlayerMotions();
    registry.RegisterAction(MakeMoveAction(motions));
    registry.RegisterAction(MakeJumpAction(motions));
}

void RegisterCombatActions(CharacterRegistry& registry, const CharacterDesc& data)
{
    RegisterExitStage(registry, data);
    if (data.role == CharacterRole::Companion)
    {
        registry.RegisterAction(MakeFollowLeaderAction(data));
    }
    registry.RegisterAction(MakeChaseAction(data));
    registry.RegisterAction(MakeRetreatAction(data));
    registry.RegisterAction(MakeAlertAction(data));
    registry.RegisterAction(MakeObserveAction(data));
    registry.RegisterAction(MakeReturnHomeAction(data));
    registry.RegisterAction(MakeMeleeAction(data));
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
        spec.playerOnly = true;
        spec.catalogOngoing = true;
        spec.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
        RegisterAction(std::move(spec));
    }
}

} // namespace toy::kit::runtime
