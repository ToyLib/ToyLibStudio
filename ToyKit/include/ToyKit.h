#pragma once
#include "KitCharacter/Asset/CharacterAsset.h"
#include "KitCharacter/Skills/SkillUse.h"
#include "KitGameplay/GameplayEffect.h"
#include "KitEvent/EventFilter.h"
#include "KitEvent/SceneSlotDesc.h"

//=============================================================================
// ToyKit.h
//  ゲーム側からシーン管理、Prefab、行動、キャラクター生成をまとめて利用するためのヘッダー。
//  シーンの開始と切り替えは GameFlow、各シーンの構築手順は IScene から確認できる。
//=============================================================================

#include "KitLight/LocalLightDesc.h"
#include "KitLight/LocalLightJson.h"
#include "KitLight/LocalLightRuntime.h"
// KitCore
#include "KitCore/ProjectPaths.h"
#include "KitCore/ProjectDefaults.h"
#include "KitCore/ProjectDefaultsJson.h"
#include "KitCore/Audio.h"
#include "KitCore/GameFlow.h"
#include "KitCore/FlowJson.h"
#include "KitCore/GameApplication.h"
#include "KitCore/KitStateMachine.h"

// KitItem
#include "KitItem/ItemJson.h"
#include "KitItem/Inventory.h"
#include "KitItem/ItemUse.h"

// KitTerrain
#include "KitTerrain/TerrainDesc.h"
#include "KitTerrain/TerrainJson.h"
#include "KitTerrain/TerrainRuntime.h"

// KitStudio
#include "KitStudio/TerrainDocument.h"
#include "KitCore/DefinitionPaths.h"

// KitScene
#include "KitScene/EnvironmentDesc.h"
#include "KitScene/SceneDefinitions.h"
#include "KitScene/SceneDefinitionResolver.h"
#include "KitScene/EnvironmentDocument.h"
#include "KitScene/EnvironmentAsset.h"
#include "KitScene/EnvironmentPresetCache.h"
#include "KitScene/EnvironmentRuntime.h"
#include "KitScene/SceneEnvironment.h"
#include "KitScene/SceneEditingSession.h"
#include "KitScene/SceneAudioDesc.h"
#include "KitScene/SceneAudioDocument.h"
#include "KitScene/SceneAudio.h"
#include "KitScene/PrimitiveDesc.h"
#include "KitScene/IScene.h"
#include "KitScene/SceneLayoutDesc.h"
#include "KitScene/SceneLayoutDocument.h"
#include "KitScene/SceneStage.h"
#include "KitScene/SceneDiagnostics.h"

// KitUI
#include "KitUI/StandardUI.h"
#include "KitUI/HUD/HudJson.h"
#include "KitUI/HUD/ActorHud.h"
#include "KitUI/HUD/HudBindings.h"
#include "KitUI/HUD/HudWidgets.h"

// KitEvent
#include "KitEvent/EventBus.h"
#include "KitEvent/EventRegistry.h"
#include "KitEvent/EventDocument.h"
#include "KitEvent/StandardEvents.h"
#include "KitEvent/Signal.h"
#include "KitEvent/Events.h"
#include "KitEvent/EventTriggerComponent.h"

// KitPrefab
#include "KitPrefab/Prefab.h"

// KitObject
#include "KitObject/StaticObjectDesc.h"
#include "KitObject/StaticObject.h"
#include "KitObject/StaticObjectPlacement.h"
#include "KitObject/ObjectDesc.h"
#include "KitObject/ObjectAsset.h"
#include "KitObject/ObjectJson.h"
#include "KitObject/SceneCaptureDesc.h"
#include "KitObject/SceneCaptureJson.h"
#include "KitObject/SceneCaptureRuntime.h"
#include "KitObject/ObjectRuntime.h"
#include "KitObject/EffectActor.h"
#include "KitObject/EffectActorDesc.h"
#include "KitObject/EffectActorJson.h"
#include "KitObject/EffectActorRuntime.h"

// KitParticle
#include "KitParticle/ParticleEffectDesc.h"
#include "KitParticle/ParticleRuntime.h"
#include "KitParticle/ParticleCatalog.h"
#include "KitParticle/ParticleJson.h"

// KitProjectile
#include "KitProjectile/ProjectileDesc.h"
#include "KitProjectile/ProjectileJson.h"
#include "KitProjectile/ProjectileResolver.h"
#include "KitProjectile/ProjectileAsset.h"
#include "KitProjectile/ProjectileCreateInfo.h"
#include "KitProjectile/Projectile.h"
#include "KitProjectile/ProjectileShot.h"
#include "KitProjectile/ProjectileGroup.h"
#include "KitProjectile/ProjectileEffect.h"

// KitGameplay
#include "KitGameplay/Interaction.h"
#include "KitGameplay/InteractionSpec.h"
#include "KitGameplay/Cooldown.h"
#include "KitGameplay/TimedRound.h"
#include "KitGameplay/ResourcePool.h"
#include "KitGameplay/TargetSelector.h"
#include "KitGameplay/MovementUtil.h"

// KitPhase
#include "KitPhase/PhaseDesc.h"
#include "KitPhase/PhaseJson.h"
#include "KitPhase/PhaseController.h"

// KitSpawn
#include "KitSpawn/SpawnGroup.h"
#include "KitSpawn/Spawner.h"
#include "KitSpawn/SpawnDifficultyJson.h"

// KitBehavior
#include "KitBehavior/AgentPlacement.h"
#include "KitBehavior/IBehavior.h"
#include "KitBehavior/Agent.h"

// KitCharacter
#include "KitCharacter/Behavior/PatrolRoute.h"
#include "KitCharacter/MakeAgent.h"
#include "KitCharacter/Behavior/StateGraphJson.h"
#include "KitCharacter/Definition/CharacterDesc.h"
#include "KitCharacter/CharacterCreateInfo.h"
#include "KitCharacter/Character.h"
#include "KitCharacter/Definition/CharacterCatalog.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/Behavior/StateMachinePresets.h"
#include "KitCharacter/Control/PlayerControls.h"
#include "KitCharacter/Behavior/CombatSettings.h"

// KitScenario
#include "KitScenario/DialogueShot.h"
#include "KitScenario/ScenarioDesc.h"
#include "KitScenario/ScenarioDocument.h"
#include "KitScenario/ScenarioJson.h"
#include "KitScenario/ScenarioCatalog.h"
#include "KitScenario/ScenarioPlayer.h"
#include "KitScenario/DialogueController.h"
