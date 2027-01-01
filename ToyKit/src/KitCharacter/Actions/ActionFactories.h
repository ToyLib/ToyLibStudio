#pragma once
#include "KitCharacter/Module/CharacterRegistry.h"

namespace toy::kit::runtime {

void RegisterCast(CharacterRegistry& registry, const CharacterDesc& data, const CastDesc& cast);
void RegisterRush(CharacterRegistry& registry, const RushDesc& settings, int clip);
void RegisterProjectileAttack(CharacterRegistry& registry, const ProjectileAttackDesc& settings);
ActionSpec MakeAdjustDistanceAction(const CharacterDesc& data);
ActionSpec MakeAlertAction(const CharacterDesc& data);
ActionSpec MakeChaseAction(const CharacterDesc& data);
ActionSpec MakeFaceTargetAction();
void RegisterExitStage(CharacterRegistry& registry, const CharacterDesc& data);
ActionSpec MakeFleeAction(const CharacterDesc& data);
ActionSpec MakeFollowLeaderAction(const CharacterDesc& data);
ActionSpec MakeWaitAction();
ActionSpec MakeIdleAction(int idle);
ActionSpec MakeJumpAction(const ResolvedMotions& motions);
ActionSpec MakeLockTargetAction();
ActionSpec MakeGuardAction(const CharacterDesc& data, const GuardDesc& settings);
ActionSpec MakeDodgeAction(const CharacterDesc& data, const DodgeDesc& settings);
ActionSpec MakeMoveToAction(const CharacterDesc& data, bool tracking = false);
ActionSpec MakeMoveAction(const ResolvedMotions& motions, const PlayerControlDesc& control);
ActionSpec MakeObserveAction(const CharacterDesc& data);
ActionSpec MakePatrolAction();
ActionSpec MakeFixedPlayMotion(const CharacterDesc& data, const PlayMotionDesc& play);
ActionSpec MakePlayMotionAction(const CharacterDesc& data);
ActionSpec MakeReleaseTargetAction();
ActionSpec MakeRetreatAction(const CharacterDesc& data);
ActionSpec MakeReturnHomeAction(const CharacterDesc& data);
ActionSpec MakeRunToTargetAction(const CharacterDesc& data);
ActionSpec MakeSelectTargetAction();
ActionSpec MakeSetLightAction();
ActionSpec MakeOrbitAction(const CharacterDesc& data);
ActionSpec MakeStrafeAction(const CharacterDesc& data, bool glide = false);
ActionSpec MakeWalkToOffsetAction(const CharacterDesc& data);

} // namespace toy::kit::runtime
