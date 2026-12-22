#pragma once

//=============================================================================
// ToyKit.h
//  ゲーム側からシーン管理、Prefab、行動、キャラクター生成をまとめて利用するためのヘッダー。
//  シーンの開始と切り替えは GameFlow、各シーンの構築手順は IScene から確認できる。
//=============================================================================

#include "KitLight/LocalLightDesc.h"
// KitCore
#include "KitCore/ProjectPaths.h"
#include "KitCore/ProjectDefaults.h"
#include "KitCore/Audio.h"
#include "KitCore/GameFlow.h"
#include "KitCore/GameApplication.h"
#include "KitCore/KitStateMachine.h"

// KitStudio
#include "KitStudio/GearPaths.h"

// KitScene
#include "KitScene/PrimitiveDesc.h"
#include "KitScene/IScene.h"
#include "KitScene/SceneLayoutDesc.h"
#include "KitScene/SceneLayoutDocument.h"
#include "KitScene/SceneStage.h"
#include "KitScene/SceneDiagnostics.h"

// KitUI
#include "KitUI/StandardUI.h"
#include "KitUI/HUD/HudWidgets.h"

// KitSignal
#include "KitSignal/Signal.h"
#include "KitSignal/Events.h"
#include "KitSignal/EventTriggerComponent.h"

// KitPrefab
#include "KitPrefab/Prefab.h"

// KitObject
#include "KitObject/StaticObjectDesc.h"
#include "KitObject/StaticObject.h"
#include "KitObject/StaticObjectPlacement.h"
#include "KitObject/ObjectData.h"
#include "KitObject/SceneCaptureData.h"
#include "KitObject/ObjectPlacement.h"
#include "KitObject/EffectActor.h"

// KitParticle
#include "KitParticle/ParticleDefinition.h"

// KitProjectile
#include "KitProjectile/ProjectileDesc.h"
#include "KitProjectile/Projectile.h"

// KitGameplay
#include "KitGameplay/Interaction.h"
#include "KitGameplay/Cooldown.h"
#include "KitGameplay/TimedRound.h"
#include "KitGameplay/ResourcePool.h"
#include "KitGameplay/TargetSelector.h"
#include "KitGameplay/MovementUtil.h"

// KitSpawn
#include "KitSpawn/SpawnGroup.h"
#include "KitSpawn/Spawner.h"

// KitBehavior
#include "KitBehavior/IBehavior.h"
#include "KitBehavior/CompositeBehavior.h"
#include "KitBehavior/Actions/ChaseAction.h"
#include "KitBehavior/Actions/FleeAction.h"
#include "KitBehavior/Actions/IdleAction.h"
#include "KitBehavior/Actions/ObserveAction.h"
#include "KitBehavior/Actions/ReturnAction.h"
#include "KitBehavior/Actions/StrafeAction.h"
#include "KitBehavior/Actions/WanderAction.h"
#include "KitBehavior/Agent.h"
#include "KitBehavior/MakeAgent.h"
#include "KitBehavior/Presets/PatrolBehavior.h"
#include "KitBehavior/Presets/ChaseBehaviorDesc.h"
#include "KitBehavior/Presets/ChaseBehavior.h"
#include "KitBehavior/Presets/FleeBehaviorDesc.h"
#include "KitBehavior/Presets/FleeBehavior.h"
#include "KitBehavior/Presets/WanderBehaviorDesc.h"
#include "KitBehavior/Presets/WanderBehavior.h"
#include "KitBehavior/Presets/FollowBehaviorDesc.h"
#include "KitBehavior/Presets/FollowBehavior.h"
#include "KitBehavior/Presets/GuardBehaviorDesc.h"
#include "KitBehavior/Presets/GuardBehavior.h"

// KitCharacter
#include "KitCharacter/CharacterDesc.h"
#include "KitCharacter/CharacterCreateInfo.h"
#include "KitCharacter/Character.h"
#include "KitCharacter/CharacterCatalog.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/StateMachinePresets.h"
#include "KitCharacter/Control/PlayerControls.h"
#include "KitCharacter/Behavior/CombatBehavior.h"

// KitScenario
#include "KitScenario/DialogueShot.h"
#include "KitScenario/ScenarioPlayer.h"
#include "KitScenario/DialogueController.h"
