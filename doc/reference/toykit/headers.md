# ToyKit 宣言索引

[機能別の説明](README.md)

`tools/Scripts/manual_index.py` で更新します。型名はファイル内の宣言を探す手掛かりです。自由関数やメンバー、条件付き宣言の詳細はヘッダーを開いてください。
統合は入口、直接はその include 先、個別はその他のヘッダーです。内部用の型も含みます。


## GearDebug

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`GearDebug/DebugMonitor.h`](../../../ToyKitGear/include/GearDebug/DebugMonitor.h) | `DebugMonitor` | 個別 |

## GearEditor

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`GearEditor/EditorPanel.h`](../../../ToyKitGear/include/GearEditor/EditorPanel.h) | — | 個別 |
| [`GearEditor/Environment/EnvironmentEditor.h`](../../../ToyKitGear/include/GearEditor/Environment/EnvironmentEditor.h) | `EnvironmentEditor` | 個別 |
| [`GearEditor/Environment/LocalLightEditor.h`](../../../ToyKitGear/include/GearEditor/Environment/LocalLightEditor.h) | — | 個別 |
| [`GearEditor/Environment/ParticleEditor.h`](../../../ToyKitGear/include/GearEditor/Environment/ParticleEditor.h) | — | 個別 |
| [`GearEditor/PreviewGuides.h`](../../../ToyKitGear/include/GearEditor/PreviewGuides.h) | `PreviewGuides` | 個別 |
| [`GearEditor/SceneSelector.h`](../../../ToyKitGear/include/GearEditor/SceneSelector.h) | `SceneSelector` | 個別 |
| [`GearEditor/SceneViewer.h`](../../../ToyKitGear/include/GearEditor/SceneViewer.h) | `SceneViewer` | 個別 |

## GearUI

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`GearUI/EditorUI.h`](../../../ToyKitGear/include/GearUI/EditorUI.h) | `Action` | 個別 |
| [`GearUI/ImGuiSystem.h`](../../../ToyKitGear/include/GearUI/ImGuiSystem.h) | `ImGuiSystem` | 個別 |
| [`GearUI/ImeOverlay.h`](../../../ToyKitGear/include/GearUI/ImeOverlay.h) | `ImeOverlay` | 個別 |

## KitBehavior

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitBehavior/ActionDuration.h`](../../../ToyKit/include/KitBehavior/ActionDuration.h) | — | 個別 |
| [`KitBehavior/Actions/ChaseAction.h`](../../../ToyKit/include/KitBehavior/Actions/ChaseAction.h) | `ChaseAction` | 直接 |
| [`KitBehavior/Actions/FleeAction.h`](../../../ToyKit/include/KitBehavior/Actions/FleeAction.h) | `FleeAction` | 直接 |
| [`KitBehavior/Actions/IdleAction.h`](../../../ToyKit/include/KitBehavior/Actions/IdleAction.h) | `IdleAction` | 直接 |
| [`KitBehavior/Actions/ObserveAction.h`](../../../ToyKit/include/KitBehavior/Actions/ObserveAction.h) | `ObserveAction` | 直接 |
| [`KitBehavior/Actions/ReturnAction.h`](../../../ToyKit/include/KitBehavior/Actions/ReturnAction.h) | `ReturnAction` | 直接 |
| [`KitBehavior/Actions/StrafeAction.h`](../../../ToyKit/include/KitBehavior/Actions/StrafeAction.h) | `StrafeAction` | 直接 |
| [`KitBehavior/Actions/WanderAction.h`](../../../ToyKit/include/KitBehavior/Actions/WanderAction.h) | `WanderAction` | 直接 |
| [`KitBehavior/Agent.h`](../../../ToyKit/include/KitBehavior/Agent.h) | `TypedAgent`, `AgentPlacement`, `Agent` | 直接 |
| [`KitBehavior/AgentStates.h`](../../../ToyKit/include/KitBehavior/AgentStates.h) | `AgentContext`, `AgentStateBuilder`, `AgentTransition`, `AgentStates` | 個別 |
| [`KitBehavior/CompositeBehavior.h`](../../../ToyKit/include/KitBehavior/CompositeBehavior.h) | `CompositeBehavior` | 直接 |
| [`KitBehavior/IAction.h`](../../../ToyKit/include/KitBehavior/IAction.h) | `ActionContext`, `IAction` | 個別 |
| [`KitBehavior/IAgent.h`](../../../ToyKit/include/KitBehavior/IAgent.h) | `IAgent` | 個別 |
| [`KitBehavior/IBehavior.h`](../../../ToyKit/include/KitBehavior/IBehavior.h) | `IBehavior` | 直接 |
| [`KitBehavior/MakeAgent.h`](../../../ToyKit/include/KitBehavior/MakeAgent.h) | — | 直接 |
| [`KitBehavior/Presets/ChaseBehavior.h`](../../../ToyKit/include/KitBehavior/Presets/ChaseBehavior.h) | `ChaseState`, `ChaseBehavior` | 直接 |
| [`KitBehavior/Presets/ChaseBehaviorDesc.h`](../../../ToyKit/include/KitBehavior/Presets/ChaseBehaviorDesc.h) | `ChaseBehaviorDesc` | 直接 |
| [`KitBehavior/Presets/FleeBehavior.h`](../../../ToyKit/include/KitBehavior/Presets/FleeBehavior.h) | `FleeState`, `FleeBehavior` | 直接 |
| [`KitBehavior/Presets/FleeBehaviorDesc.h`](../../../ToyKit/include/KitBehavior/Presets/FleeBehaviorDesc.h) | `FleeBehaviorDesc` | 直接 |
| [`KitBehavior/Presets/FollowBehavior.h`](../../../ToyKit/include/KitBehavior/Presets/FollowBehavior.h) | `FollowState`, `FollowBehavior` | 直接 |
| [`KitBehavior/Presets/FollowBehaviorDesc.h`](../../../ToyKit/include/KitBehavior/Presets/FollowBehaviorDesc.h) | `FollowBehaviorDesc` | 直接 |
| [`KitBehavior/Presets/GuardBehavior.h`](../../../ToyKit/include/KitBehavior/Presets/GuardBehavior.h) | `GuardState`, `GuardBehavior` | 直接 |
| [`KitBehavior/Presets/GuardBehaviorDesc.h`](../../../ToyKit/include/KitBehavior/Presets/GuardBehaviorDesc.h) | `GuardBehaviorDesc` | 直接 |
| [`KitBehavior/Presets/PatrolBehavior.h`](../../../ToyKit/include/KitBehavior/Presets/PatrolBehavior.h) | `PatrolBehavior` | 直接 |
| [`KitBehavior/Presets/WanderBehavior.h`](../../../ToyKit/include/KitBehavior/Presets/WanderBehavior.h) | `WanderState`, `WanderBehavior` | 直接 |
| [`KitBehavior/Presets/WanderBehaviorDesc.h`](../../../ToyKit/include/KitBehavior/Presets/WanderBehaviorDesc.h) | `WanderBehaviorDesc` | 直接 |

## KitCharacter

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitCharacter/AttackAction.h`](../../../ToyKit/include/KitCharacter/AttackAction.h) | `AbilityResource`, `AttackSpec`, `AttackAction`, `PlayerAttack`, `MagicAction` | 個別 |
| [`KitCharacter/Behavior/CombatBehavior.h`](../../../ToyKit/include/KitCharacter/Behavior/CombatBehavior.h) | `CombatState`, `AfterAttack`, `CombatBehavior` | 直接 |
| [`KitCharacter/Behavior/CombatBehaviorDesc.h`](../../../ToyKit/include/KitCharacter/Behavior/CombatBehaviorDesc.h) | `CombatTrigger`, `CombatStyle`, `CombatPersonality`, `TargetingDesc`, `CombatBehaviorDesc` | 個別 |
| [`KitCharacter/BehaviorData.h`](../../../ToyKit/include/KitCharacter/BehaviorData.h) | `CompanionDesc`, `BehaviorArgs`, `StateDefinition`, `AgentSettings`, `StateTuning`, `BehaviorParameter` | 個別 |
| [`KitCharacter/Character.h`](../../../ToyKit/include/KitCharacter/Character.h) | `Character` | 直接 |
| [`KitCharacter/CharacterAPIExporter.h`](../../../ToyKit/include/KitCharacter/CharacterAPIExporter.h) | `CharacterAPIExporter` | 個別 |
| [`KitCharacter/CharacterBehavior.h`](../../../ToyKit/include/KitCharacter/CharacterBehavior.h) | `Operation`, `Transition`, `Phase`, `CharacterStateMachine`, `Observation`, `Condition`, `Rule`, `RuleBasedAgent`, `ActionResult`, `WalkOffset`, `LightSwitch`, `ActionRequest`, `ActionHandler`, `ActionHandle`, `ActionStatus`, `ActionRun`, `ActionInstance`, `ActionPolicy`, `ActionSpec`, `ActionController`, `ActionReceipt`, `BehaviorContext`, `Behavior`, `StateGraph` | 個別 |
| [`KitCharacter/CharacterCatalog.h`](../../../ToyKit/include/KitCharacter/CharacterCatalog.h) | `CharacterEntry`, `CharacterCatalog` | 直接 |
| [`KitCharacter/CharacterCombat.h`](../../../ToyKit/include/KitCharacter/CharacterCombat.h) | `AttackTiming`, `CharacterCombat` | 個別 |
| [`KitCharacter/CharacterCreateInfo.h`](../../../ToyKit/include/KitCharacter/CharacterCreateInfo.h) | `CharacterStatus`, `CharacterStatusRules`, `CharacterCreateInfo` | 直接 |
| [`KitCharacter/CharacterDesc.h`](../../../ToyKit/include/KitCharacter/CharacterDesc.h) | `Collider`, `CharacterRole`, `CombatRequirement`, `CharacterLightDesc`, `AppearanceDesc`, `VisionDesc`, `CombatDesc`, `CharacterDesc` | 直接 |
| [`KitCharacter/CharacterFactory.h`](../../../ToyKit/include/KitCharacter/CharacterFactory.h) | `NPCFactory`, `EnemyFactory`, `CompanionFactory`, `EnemyTargeting` | 直接 |
| [`KitCharacter/CharacterFile.h`](../../../ToyKit/include/KitCharacter/CharacterFile.h) | — | 個別 |
| [`KitCharacter/CharacterMarker.h`](../../../ToyKit/include/KitCharacter/CharacterMarker.h) | `CharacterMarker` | 個別 |
| [`KitCharacter/CharacterModule.h`](../../../ToyKit/include/KitCharacter/CharacterModule.h) | `ActionDefinition`, `ResidentAction`, `InstantAction`, `ServiceAction`, `Action`, `Behavior`, `StateGraphBuilder`, `CharacterModule` | 個別 |
| [`KitCharacter/CharacterRegistry.h`](../../../ToyKit/include/KitCharacter/CharacterRegistry.h) | `CharacterRegistry`, `CharacterDefinitions` | 個別 |
| [`KitCharacter/CharacterRuntime.h`](../../../ToyKit/include/KitCharacter/CharacterRuntime.h) | `CharacterRuntime` | 個別 |
| [`KitCharacter/Companion.h`](../../../ToyKit/include/KitCharacter/Companion.h) | — | 個別 |
| [`KitCharacter/Control/PlayerControlDesc.h`](../../../ToyKit/include/KitCharacter/Control/PlayerControlDesc.h) | `PlayerMotionDesc`, `PlayerMotions`, `PlayerControlDesc`, `PlayerMotionBinding` | 個別 |
| [`KitCharacter/Control/PlayerControls.h`](../../../ToyKit/include/KitCharacter/Control/PlayerControls.h) | — | 直接 |
| [`KitCharacter/LockOnController.h`](../../../ToyKit/include/KitCharacter/LockOnController.h) | `LockOnController` | 個別 |
| [`KitCharacter/MotionController.h`](../../../ToyKit/include/KitCharacter/MotionController.h) | `MotionController` | 個別 |
| [`KitCharacter/MotionDesc.h`](../../../ToyKit/include/KitCharacter/MotionDesc.h) | `MotionDesc`, `MotionBinding` | 個別 |
| [`KitCharacter/ResidentActions.h`](../../../ToyKit/include/KitCharacter/ResidentActions.h) | `ResidentActions` | 個別 |
| [`KitCharacter/StateMachinePresets.h`](../../../ToyKit/include/KitCharacter/StateMachinePresets.h) | `StateMachinePreset`, `EmptyStateMachine`, `IdleStateMachine`, `PlayerStateMachine`, `NpcPatrolStateMachine`, `PatrolStateMachine`, `EnemyStateMachine`, `CompanionStateMachine`, `StateMachineOption` | 直接 |

## KitCore

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitCore/Audio.h`](../../../ToyKit/include/KitCore/Audio.h) | — | 直接 |
| [`KitCore/FlowDefinition.h`](../../../ToyKit/include/KitCore/FlowDefinition.h) | `FlowDefinition` | 個別 |
| [`KitCore/GameApplication.h`](../../../ToyKit/include/KitCore/GameApplication.h) | `GameApplication` | 直接 |
| [`KitCore/GameFlow.h`](../../../ToyKit/include/KitCore/GameFlow.h) | `FlowState`, `GameFlow` | 直接 |
| [`KitCore/KitStateMachine.h`](../../../ToyKit/include/KitCore/KitStateMachine.h) | `KitStateMachine` | 直接 |
| [`KitCore/ProjectDefaults.h`](../../../ToyKit/include/KitCore/ProjectDefaults.h) | `ProjectDefaults` | 直接 |
| [`KitCore/ProjectPaths.h`](../../../ToyKit/include/KitCore/ProjectPaths.h) | `ProjectPaths` | 直接 |

## KitGameplay

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitGameplay/Cooldown.h`](../../../ToyKit/include/KitGameplay/Cooldown.h) | `Cooldown` | 直接 |
| [`KitGameplay/Interaction.h`](../../../ToyKit/include/KitGameplay/Interaction.h) | `InteractionDesc`, `InteractionList` | 直接 |
| [`KitGameplay/MovementUtil.h`](../../../ToyKit/include/KitGameplay/MovementUtil.h) | — | 直接 |
| [`KitGameplay/ResourcePool.h`](../../../ToyKit/include/KitGameplay/ResourcePool.h) | `ResourcePool` | 直接 |
| [`KitGameplay/TargetSelector.h`](../../../ToyKit/include/KitGameplay/TargetSelector.h) | `TargetPolicy`, `TargetSelector` | 直接 |
| [`KitGameplay/TimedRound.h`](../../../ToyKit/include/KitGameplay/TimedRound.h) | `TimedRound` | 直接 |

## KitLight

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitLight/LocalLightDesc.h`](../../../ToyKit/include/KitLight/LocalLightDesc.h) | `LocalLightType`, `LocalLightDesc` | 直接 |
| [`KitLight/LocalLightJson.h`](../../../ToyKit/include/KitLight/LocalLightJson.h) | — | 個別 |

## KitObject

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitObject/EffectActor.h`](../../../ToyKit/include/KitObject/EffectActor.h) | `EffectActor` | 直接 |
| [`KitObject/EffectActorDesc.h`](../../../ToyKit/include/KitObject/EffectActorDesc.h) | `EffectAttachment`, `EffectActorDesc` | 個別 |
| [`KitObject/ObjectData.h`](../../../ToyKit/include/KitObject/ObjectData.h) | `ObjectOutline`, `SimpleShadowMode`, `ObjectData` | 直接 |
| [`KitObject/ObjectPlacement.h`](../../../ToyKit/include/KitObject/ObjectPlacement.h) | — | 直接 |
| [`KitObject/SceneCaptureData.h`](../../../ToyKit/include/KitObject/SceneCaptureData.h) | `CaptureMount`, `CaptureAttachment`, `MountedCapture`, `SceneCaptureData` | 直接 |
| [`KitObject/StaticObject.h`](../../../ToyKit/include/KitObject/StaticObject.h) | `StaticObject` | 直接 |
| [`KitObject/StaticObjectDesc.h`](../../../ToyKit/include/KitObject/StaticObjectDesc.h) | `StaticObjectDesc` | 直接 |
| [`KitObject/StaticObjectPlacement.h`](../../../ToyKit/include/KitObject/StaticObjectPlacement.h) | `StaticObjectPlacement` | 直接 |

## KitParticle

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitParticle/ParticleDefinition.h`](../../../ToyKit/include/KitParticle/ParticleDefinition.h) | `ParticleRef`, `ParticleDefinition` | 直接 |
| [`KitParticle/ParticleJson.h`](../../../ToyKit/include/KitParticle/ParticleJson.h) | — | 個別 |

## KitPrefab

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitPrefab/Prefab.h`](../../../ToyKit/include/KitPrefab/Prefab.h) | `LifecycleState`, `LifecycleDesc`, `LifecycleEvent`, `Prefab` | 直接 |
| [`KitPrefab/TargetHandle.h`](../../../ToyKit/include/KitPrefab/TargetHandle.h) | `TargetHandle` | 個別 |

## KitProjectile

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitProjectile/Projectile.h`](../../../ToyKit/include/KitProjectile/Projectile.h) | `Projectile` | 直接 |
| [`KitProjectile/ProjectileDesc.h`](../../../ToyKit/include/KitProjectile/ProjectileDesc.h) | `ProjectileDesc` | 直接 |
| [`KitProjectile/ProjectileMotion.h`](../../../ToyKit/include/KitProjectile/ProjectileMotion.h) | `ProjectileMotionDesc`, `ProjectileMotion` | 個別 |

## KitScenario

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitScenario/DialogueController.h`](../../../ToyKit/include/KitScenario/DialogueController.h) | `DialogueActor`, `DialogueController` | 直接 |
| [`KitScenario/DialogueShot.h`](../../../ToyKit/include/KitScenario/DialogueShot.h) | `DialogueShotDesc`, `DialogueShot` | 直接 |
| [`KitScenario/ScenarioPlayer.h`](../../../ToyKit/include/KitScenario/ScenarioPlayer.h) | `ScenarioRoute`, `ScenarioCamera`, `ScenarioLine`, `ScenarioDesc`, `ScenarioCatalog`, `ScenarioPlayer` | 直接 |

## KitScene

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitScene/IScene.h`](../../../ToyKit/include/KitScene/IScene.h) | `PlayerSpawnDesc`, `NPCTalkDesc`, `SceneCheckInput`, `SceneContext`, `IScene` | 直接 |
| [`KitScene/PrimitiveDesc.h`](../../../ToyKit/include/KitScene/PrimitiveDesc.h) | `Box`, `Sphere`, `Plane`, `Cylinder`, `Cone`, `Capsule`, `Ring`, `Grid`, `Shape`, `PrimitiveDesc` | 直接 |
| [`KitScene/SceneAudio.h`](../../../ToyKit/include/KitScene/SceneAudio.h) | `BGMMode`, `SceneAudioDesc`, `SceneAudio` | 個別 |
| [`KitScene/SceneCharacters.h`](../../../ToyKit/include/KitScene/SceneCharacters.h) | `SceneCharacters` | 個別 |
| [`KitScene/SceneDiagnostics.h`](../../../ToyKit/include/KitScene/SceneDiagnostics.h) | `SceneDiagnostics` | 直接 |
| [`KitScene/SceneEnvironment.h`](../../../ToyKit/include/KitScene/SceneEnvironment.h) | `SkyType`, `TimeDesc`, `WeatherDesc`, `LightingDesc`, `FogDesc`, `EnvironmentDesc`, `SceneEnvironment` | 個別 |
| [`KitScene/SceneLayoutDesc.h`](../../../ToyKit/include/KitScene/SceneLayoutDesc.h) | `PlacementDesc`, `MarkerRoute`, `MarkerDesc`, `ResolvedMarkerRoute`, `MarkerView`, `PlayArea`, `OceanSettings`, `GroundDesc`, `BackgroundFit`, `Background2DDesc`, `SceneLayoutDesc` | 直接 |
| [`KitScene/SceneLayoutDocument.h`](../../../ToyKit/include/KitScene/SceneLayoutDocument.h) | `SceneLayoutDocument` | 直接 |
| [`KitScene/ScenePostEffect.h`](../../../ToyKit/include/KitScene/ScenePostEffect.h) | `SceneEffectStage`, `ScenePostEffectSettings`, `PostEffectPlayback`, `ScenePostEffect` | 個別 |
| [`KitScene/SceneStage.h`](../../../ToyKit/include/KitScene/SceneStage.h) | `SceneStage` | 直接 |

## KitScript

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitScript/LuaAPIRegistry.h`](../../../ToyKit/include/KitScript/LuaAPIRegistry.h) | `LuaContext`, `LuaAPIRegistry` | 個別 |
| [`KitScript/LuaBehavior.h`](../../../ToyKit/include/KitScript/LuaBehavior.h) | `LuaScalar`, `LuaTable`, `LuaArgument`, `LuaResult`, `LuaBehavior` | 個別 |
| [`KitScript/LuaEngine.h`](../../../ToyKit/include/KitScript/LuaEngine.h) | `LuaLog`, `LuaEngine` | 個別 |

## KitSignal

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitSignal/EventRouter.h`](../../../ToyKit/include/KitSignal/EventRouter.h) | `EventTarget`, `BehaviorEvent`, `EventRouter` | 個別 |
| [`KitSignal/EventTriggerComponent.h`](../../../ToyKit/include/KitSignal/EventTriggerComponent.h) | `EventTriggeredEvent`, `EventTriggerComponent` | 直接 |
| [`KitSignal/Events.h`](../../../ToyKit/include/KitSignal/Events.h) | `CollisionEvent`, `GroundedEvent`, `AttackActiveEvent`, `DamageEvent`, `AttackReceivedEvent`, `AttackHitEvent`, `PlayModeEvent` | 直接 |
| [`KitSignal/Signal.h`](../../../ToyKit/include/KitSignal/Signal.h) | `Signal` | 直接 |

## KitSpawn

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitSpawn/SpawnGroup.h`](../../../ToyKit/include/KitSpawn/SpawnGroup.h) | `SpawnGroup` | 直接 |
| [`KitSpawn/Spawner.h`](../../../ToyKit/include/KitSpawn/Spawner.h) | `SpawnPointDesc`, `SpawnerDesc`, `Spawner` | 直接 |

## KitStudio

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitStudio/GearPaths.h`](../../../ToyKit/include/KitStudio/GearPaths.h) | `GearPaths` | 直接 |
| [`KitStudio/StudioSettings.h`](../../../ToyKit/include/KitStudio/StudioSettings.h) | `StudioSettings` | 個別 |
| [`KitStudio/TerrainAsset.h`](../../../ToyKit/include/KitStudio/TerrainAsset.h) | `TerrainAsset` | 個別 |

## KitUI

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitUI/HUD/HudLayoutDesc.h`](../../../ToyKit/include/KitUI/HUD/HudLayoutDesc.h) | `HudSlotType`, `HudMessageStyle`, `HudNineSlice`, `HudWidgetStyle`, `HudSlotDesc`, `HudLayoutDesc`, `HudAssignment`, `HudImage`, `HudBindings` | 個別 |
| [`KitUI/HUD/HudWidgets.h`](../../../ToyKit/include/KitUI/HUD/HudWidgets.h) | `HudGaugeDesc`, `HudGauge` | 直接 |
| [`KitUI/PauseMenu.h`](../../../ToyKit/include/KitUI/PauseMenu.h) | `PauseMenuItem`, `PauseMenuDesc` | 個別 |
| [`KitUI/StandardUI.h`](../../../ToyKit/include/KitUI/StandardUI.h) | `StandardUI`, `ResultDesc` | 直接 |

## ToyKit

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`ToyKit.h`](../../../ToyKit/include/ToyKit.h) | — | 統合 |
