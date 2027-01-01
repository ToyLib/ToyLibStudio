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
| [`GearUI/BGMFields.h`](../../../ToyKitGear/include/GearUI/BGMFields.h) | — | 個別 |
| [`GearUI/EditorUI.h`](../../../ToyKitGear/include/GearUI/EditorUI.h) | `Action` | 個別 |
| [`GearUI/ImGuiSystem.h`](../../../ToyKitGear/include/GearUI/ImGuiSystem.h) | `ImGuiSystem` | 個別 |
| [`GearUI/ImeOverlay.h`](../../../ToyKitGear/include/GearUI/ImeOverlay.h) | `ImeOverlay` | 個別 |
| [`GearUI/LuaCompletion.h`](../../../ToyKitGear/include/GearUI/LuaCompletion.h) | `LuaCompletion`, `LuaCandidates`, `LuaLanguage` | 個別 |
| [`GearUI/LuaEditing.h`](../../../ToyKitGear/include/GearUI/LuaEditing.h) | `View` | 個別 |
| [`GearUI/LuaEditor.h`](../../../ToyKitGear/include/GearUI/LuaEditor.h) | `LuaEditor` | 個別 |
| [`GearUI/LuaEditorStyle.h`](../../../ToyKitGear/include/GearUI/LuaEditorStyle.h) | — | 個別 |
| [`GearUI/LuaSource.h`](../../../ToyKitGear/include/GearUI/LuaSource.h) | `LuaSource` | 個別 |
| [`GearUI/Text.h`](../../../ToyKitGear/include/GearUI/Text.h) | `Language` | 個別 |
| [`GearUI/Theme.h`](../../../ToyKitGear/include/GearUI/Theme.h) | `GraphColors` | 個別 |

## KitBehavior

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitBehavior/Agent.h`](../../../ToyKit/include/KitBehavior/Agent.h) | `TypedAgent`, `Agent` | 直接 |
| [`KitBehavior/AgentPlacement.h`](../../../ToyKit/include/KitBehavior/AgentPlacement.h) | `AgentPlacement` | 直接 |
| [`KitBehavior/IAgent.h`](../../../ToyKit/include/KitBehavior/IAgent.h) | `IAgent` | 個別 |
| [`KitBehavior/IBehavior.h`](../../../ToyKit/include/KitBehavior/IBehavior.h) | `IBehavior` | 直接 |

## KitCharacter

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitCharacter/Actions/AttackAction.h`](../../../ToyKit/include/KitCharacter/Actions/AttackAction.h) | `AbilityResource`, `AttackSpec`, `AttackAction`, `PlayerMeleeOptions`, `PlayerAttack`, `MagicAction` | 個別 |
| [`KitCharacter/Actions/CastAction.h`](../../../ToyKit/include/KitCharacter/Actions/CastAction.h) | `CastAction` | 個別 |
| [`KitCharacter/Actions/CastPreset.h`](../../../ToyKit/include/KitCharacter/Actions/CastPreset.h) | `CastWave`, `CastPhase`, `CastProgress` | 個別 |
| [`KitCharacter/Actions/DodgeAction.h`](../../../ToyKit/include/KitCharacter/Actions/DodgeAction.h) | `DodgeProgress` | 個別 |
| [`KitCharacter/Actions/FireProjectileAction.h`](../../../ToyKit/include/KitCharacter/Actions/FireProjectileAction.h) | `FireProjectileAction` | 個別 |
| [`KitCharacter/Actions/GuardAction.h`](../../../ToyKit/include/KitCharacter/Actions/GuardAction.h) | `GuardProgress` | 個別 |
| [`KitCharacter/Actions/HealAction.h`](../../../ToyKit/include/KitCharacter/Actions/HealAction.h) | `HealAction` | 個別 |
| [`KitCharacter/Actions/MeleeAction.h`](../../../ToyKit/include/KitCharacter/Actions/MeleeAction.h) | `TargetedAttack`, `AreaWarning`, `LeapProgress` | 個別 |
| [`KitCharacter/Asset/CharacterAsset.h`](../../../ToyKit/include/KitCharacter/Asset/CharacterAsset.h) | `PreparedBehavior`, `PreparedBehaviors`, `CharacterTemplate`, `CharacterAsset` | 直接 |
| [`KitCharacter/Asset/CharacterResolver.h`](../../../ToyKit/include/KitCharacter/Asset/CharacterResolver.h) | `CharacterDefinitions`, `ResolvedBehaviorScript`, `CharacterResolver` | 個別 |
| [`KitCharacter/Behavior/BehaviorContextAPI.h`](../../../ToyKit/include/KitCharacter/Behavior/BehaviorContextAPI.h) | `BehaviorContextMethod` | 個別 |
| [`KitCharacter/Behavior/BehaviorData.h`](../../../ToyKit/include/KitCharacter/Behavior/BehaviorData.h) | `FleeSettings`, `CompanionDesc`, `BehaviorArgs`, `ActionBindings`, `StateDefinition`, `AgentSettings`, `ExitStageDesc`, `StateTuning`, `BehaviorParameter` | 個別 |
| [`KitCharacter/Behavior/BehaviorJson.h`](../../../ToyKit/include/KitCharacter/Behavior/BehaviorJson.h) | — | 個別 |
| [`KitCharacter/Behavior/CharacterBehavior.h`](../../../ToyKit/include/KitCharacter/Behavior/CharacterBehavior.h) | `Transition`, `Phase`, `CharacterStateMachine`, `EventInbox`, `Observation`, `Condition`, `Rule`, `RuleBasedAgent`, `ActionResult`, `WalkOffset`, `LightSwitch`, `MotionRequest`, `MoveToRequest`, `DodgeRequest`, `OrbitRequest`, `WaitRequest`, `GuardRequest`, `ActionRequest`, `ActionHandler`, `ActionHandle`, `ActionStatus`, `ActionRun`, `ActionInstance`, `ActionPolicy`, `ActionArgument`, `ActionSource`, `ActionSpec`, `ActionController`, `ActionReceipt`, `BehaviorContext`, `Behavior` | 個別 |
| [`KitCharacter/Behavior/CombatSettings.h`](../../../ToyKit/include/KitCharacter/Behavior/CombatSettings.h) | `CombatStyle`, `CombatPersonality`, `TargetingDesc` | 直接 |
| [`KitCharacter/Behavior/LuaActions.h`](../../../ToyKit/include/KitCharacter/Behavior/LuaActions.h) | `ActionLiteral`, `ActionUsage` | 個別 |
| [`KitCharacter/Behavior/PatrolRoute.h`](../../../ToyKit/include/KitCharacter/Behavior/PatrolRoute.h) | `PatrolRoute` | 直接 |
| [`KitCharacter/Behavior/StateGraph.h`](../../../ToyKit/include/KitCharacter/Behavior/StateGraph.h) | `Operation`, `TransitionTrigger`, `StateGraph` | 個別 |
| [`KitCharacter/Behavior/StateGraphJson.h`](../../../ToyKit/include/KitCharacter/Behavior/StateGraphJson.h) | — | 直接 |
| [`KitCharacter/Behavior/StateMachinePresets.h`](../../../ToyKit/include/KitCharacter/Behavior/StateMachinePresets.h) | `StateMachinePreset`, `EmptyStateMachine`, `IdleStateMachine`, `PlayerStateMachine`, `NpcPatrolStateMachine`, `PatrolStateMachine`, `EnemyStateMachine`, `CompanionStateMachine`, `StateMachineOption` | 直接 |
| [`KitCharacter/Character.h`](../../../ToyKit/include/KitCharacter/Character.h) | `Character` | 直接 |
| [`KitCharacter/CharacterCreateInfo.h`](../../../ToyKit/include/KitCharacter/CharacterCreateInfo.h) | `CharacterStatus`, `CharacterStatusRules`, `NameBoardDesc`, `CharacterCreateInfo` | 直接 |
| [`KitCharacter/CharacterFactory.h`](../../../ToyKit/include/KitCharacter/CharacterFactory.h) | `NPCFactory`, `EnemyFactory`, `CompanionFactory`, `EnemyTargeting` | 直接 |
| [`KitCharacter/CharacterRuntime.h`](../../../ToyKit/include/KitCharacter/CharacterRuntime.h) | `CharacterRuntime` | 個別 |
| [`KitCharacter/Combat/AttackPath.h`](../../../ToyKit/include/KitCharacter/Combat/AttackPath.h) | — | 個別 |
| [`KitCharacter/Combat/CharacterCombat.h`](../../../ToyKit/include/KitCharacter/Combat/CharacterCombat.h) | `AttackTiming`, `CharacterCombat` | 個別 |
| [`KitCharacter/Combat/Health.h`](../../../ToyKit/include/KitCharacter/Combat/Health.h) | — | 個別 |
| [`KitCharacter/Combat/LockOnController.h`](../../../ToyKit/include/KitCharacter/Combat/LockOnController.h) | `LockOnController` | 個別 |
| [`KitCharacter/Control/PlayerControlDesc.h`](../../../ToyKit/include/KitCharacter/Control/PlayerControlDesc.h) | `PlayerControlDesc` | 個別 |
| [`KitCharacter/Control/PlayerControls.h`](../../../ToyKit/include/KitCharacter/Control/PlayerControls.h) | — | 直接 |
| [`KitCharacter/Definition/CharacterCatalog.h`](../../../ToyKit/include/KitCharacter/Definition/CharacterCatalog.h) | `CharacterEntry`, `CharacterCatalog` | 直接 |
| [`KitCharacter/Definition/CharacterDesc.h`](../../../ToyKit/include/KitCharacter/Definition/CharacterDesc.h) | `Collider`, `HurtboxDesc`, `HitboxDesc`, `HitWindow`, `CharacterRole`, `CombatRequirement`, `CharacterLightDesc`, `AppearanceDesc`, `VisionDesc`, `CombatDesc`, `ResourceDesc`, `SkillCategory`, `SkillType`, `SkillSound`, `SkillDesc`, `FlightDesc`, `RushDesc`, `ProjectileAttackDesc`, `CastSeconds`, `CastMotion`, `CastDesc`, `GuardDesc`, `DodgeWindow`, `DodgeDesc`, `PresetActionDesc`, `MeleeApproach`, `WindowMeleeDesc`, `LeapAttackDesc`, `MotionPlayback`, `TargetedMotion`, `PlayMotionDesc`, `ApplyEffectDesc`, `AreaAttackDesc`, `CombatHealDesc`, `ActionBindingDesc`, `CharacterDesc` | 直接 |
| [`KitCharacter/Definition/CharacterFile.h`](../../../ToyKit/include/KitCharacter/Definition/CharacterFile.h) | `MotionClips` | 個別 |
| [`KitCharacter/Definition/CharacterMarker.h`](../../../ToyKit/include/KitCharacter/Definition/CharacterMarker.h) | `CharacterMarker` | 個別 |
| [`KitCharacter/Definition/ColliderLimits.h`](../../../ToyKit/include/KitCharacter/Definition/ColliderLimits.h) | `ColliderLimits` | 個別 |
| [`KitCharacter/FootstepSurface.h`](../../../ToyKit/include/KitCharacter/FootstepSurface.h) | `FootstepArea`, `FootstepSounds` | 個別 |
| [`KitCharacter/MakeAgent.h`](../../../ToyKit/include/KitCharacter/MakeAgent.h) | — | 直接 |
| [`KitCharacter/Module/CharacterAPIExporter.h`](../../../ToyKit/include/KitCharacter/Module/CharacterAPIExporter.h) | `CharacterAPIExporter` | 個別 |
| [`KitCharacter/Module/CharacterModule.h`](../../../ToyKit/include/KitCharacter/Module/CharacterModule.h) | `ActionDefinition`, `ResidentAction`, `InstantAction`, `ServiceAction`, `Action`, `Behavior`, `StateGraphBuilder`, `CharacterModule` | 個別 |
| [`KitCharacter/Module/CharacterRegistry.h`](../../../ToyKit/include/KitCharacter/Module/CharacterRegistry.h) | `CastEffect`, `CharacterRegistry`, `BehaviorDeclaration` | 個別 |
| [`KitCharacter/Module/ResidentActions.h`](../../../ToyKit/include/KitCharacter/Module/ResidentActions.h) | `ResidentActions` | 個別 |
| [`KitCharacter/Motion/MotionController.h`](../../../ToyKit/include/KitCharacter/Motion/MotionController.h) | `MotionController` | 個別 |
| [`KitCharacter/Motion/MotionTable.h`](../../../ToyKit/include/KitCharacter/Motion/MotionTable.h) | `MotionKey`, `MotionTable`, `ResolvedMotions`, `MotionBinding` | 個別 |
| [`KitCharacter/Skills/PlayerSkills.h`](../../../ToyKit/include/KitCharacter/Skills/PlayerSkills.h) | `PlayerSkills` | 個別 |
| [`KitCharacter/Skills/SkillProjectiles.h`](../../../ToyKit/include/KitCharacter/Skills/SkillProjectiles.h) | `SkillProjectile`, `SkillProjectiles` | 個別 |
| [`KitCharacter/Skills/SkillUse.h`](../../../ToyKit/include/KitCharacter/Skills/SkillUse.h) | `SkillUseResult`, `SkillUseReport` | 直接 |

## KitCore

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitCore/Audio.h`](../../../ToyKit/include/KitCore/Audio.h) | — | 直接 |
| [`KitCore/DefinitionPaths.h`](../../../ToyKit/include/KitCore/DefinitionPaths.h) | `DefinitionPaths` | 直接 |
| [`KitCore/FlowDefinition.h`](../../../ToyKit/include/KitCore/FlowDefinition.h) | `FlowDefinition` | 個別 |
| [`KitCore/FlowDocument.h`](../../../ToyKit/include/KitCore/FlowDocument.h) | `FlowDocument` | 個別 |
| [`KitCore/FlowJson.h`](../../../ToyKit/include/KitCore/FlowJson.h) | — | 直接 |
| [`KitCore/FlowProject.h`](../../../ToyKit/include/KitCore/FlowProject.h) | `ScenePlacements`, `ScenarioTransition`, `FlowScene`, `FlowProject`, `SceneCatalog`, `ScenarioFile`, `PhaseFile` | 個別 |
| [`KitCore/GameApplication.h`](../../../ToyKit/include/KitCore/GameApplication.h) | `GameApplication` | 直接 |
| [`KitCore/GameFlow.h`](../../../ToyKit/include/KitCore/GameFlow.h) | `FlowState`, `GameFlow` | 直接 |
| [`KitCore/Icon.h`](../../../ToyKit/include/KitCore/Icon.h) | — | 個別 |
| [`KitCore/KitStateMachine.h`](../../../ToyKit/include/KitCore/KitStateMachine.h) | `KitStateMachine` | 直接 |
| [`KitCore/LuaSourceCache.h`](../../../ToyKit/include/KitCore/LuaSourceCache.h) | `LuaSourceCache` | 個別 |
| [`KitCore/ProjectDefaults.h`](../../../ToyKit/include/KitCore/ProjectDefaults.h) | `ProjectDefaults` | 直接 |
| [`KitCore/ProjectDefaultsJson.h`](../../../ToyKit/include/KitCore/ProjectDefaultsJson.h) | — | 直接 |
| [`KitCore/ProjectDefinitionResolver.h`](../../../ToyKit/include/KitCore/ProjectDefinitionResolver.h) | `StartupError`, `ProjectDefinitionResolver` | 個別 |
| [`KitCore/ProjectPaths.h`](../../../ToyKit/include/KitCore/ProjectPaths.h) | `ProjectPaths` | 直接 |

## KitCutscene

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitCutscene/Cutscene.h`](../../../ToyKit/include/KitCutscene/Cutscene.h) | `Cutscene` | 個別 |
| [`KitCutscene/ShotSequence.h`](../../../ToyKit/include/KitCutscene/ShotSequence.h) | `ShotSample`, `ShotPlayback` | 個別 |

## KitEncounter

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitEncounter/BossEncounter.h`](../../../ToyKit/include/KitEncounter/BossEncounter.h) | `BossEncounter` | 個別 |
| [`KitEncounter/EnemyWave.h`](../../../ToyKit/include/KitEncounter/EnemyWave.h) | `EnemyWave` | 個別 |

## KitEvent

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitEvent/Event.h`](../../../ToyKit/include/KitEvent/Event.h) | `EventSource`, `EventValue`, `EventPayload`, `Event` | 個別 |
| [`KitEvent/EventBus.h`](../../../ToyKit/include/KitEvent/EventBus.h) | `Slot`, `Connection`, `EventBus` | 直接 |
| [`KitEvent/EventDesc.h`](../../../ToyKit/include/KitEvent/EventDesc.h) | `EventFieldType`, `EventFieldDesc`, `EventEmissionDesc`, `EventDesc` | 個別 |
| [`KitEvent/EventDocument.h`](../../../ToyKit/include/KitEvent/EventDocument.h) | `EventDocument`, `EventFile`, `EventUse`, `EventReferenceLocation`, `EventReference` | 直接 |
| [`KitEvent/EventFilter.h`](../../../ToyKit/include/KitEvent/EventFilter.h) | `EventFilter` | 直接 |
| [`KitEvent/EventRegistry.h`](../../../ToyKit/include/KitEvent/EventRegistry.h) | `EventRegistry` | 直接 |
| [`KitEvent/EventScope.h`](../../../ToyKit/include/KitEvent/EventScope.h) | `EventScope` | 個別 |
| [`KitEvent/EventTriggerComponent.h`](../../../ToyKit/include/KitEvent/EventTriggerComponent.h) | `EventTriggerComponent` | 直接 |
| [`KitEvent/Events.h`](../../../ToyKit/include/KitEvent/Events.h) | `CollisionEvent`, `GroundedEvent`, `AttackActiveEvent`, `DamageEvent`, `GuardedEvent`, `AttackReceivedEvent`, `AttackHitEvent`, `PlayModeEvent` | 直接 |
| [`KitEvent/SceneSlotDesc.h`](../../../ToyKit/include/KitEvent/SceneSlotDesc.h) | `SourceKind`, `SlotSource`, `SceneSlotDesc` | 直接 |
| [`KitEvent/Signal.h`](../../../ToyKit/include/KitEvent/Signal.h) | `Signal` | 直接 |
| [`KitEvent/StandardEvents.h`](../../../ToyKit/include/KitEvent/StandardEvents.h) | — | 直接 |

## KitGameplay

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitGameplay/Cooldown.h`](../../../ToyKit/include/KitGameplay/Cooldown.h) | `Cooldown` | 直接 |
| [`KitGameplay/GameplayEffect.h`](../../../ToyKit/include/KitGameplay/GameplayEffect.h) | `GameplayEffectType`, `GameplayEffectDesc`, `Definition`, `Result`, `AppliedEffects`, `Report` | 直接 |
| [`KitGameplay/Interaction.h`](../../../ToyKit/include/KitGameplay/Interaction.h) | `InteractionDesc`, `InteractionList` | 直接 |
| [`KitGameplay/InteractionSpec.h`](../../../ToyKit/include/KitGameplay/InteractionSpec.h) | `InteractionKind`, `InteractionSpec` | 直接 |
| [`KitGameplay/MovementUtil.h`](../../../ToyKit/include/KitGameplay/MovementUtil.h) | — | 直接 |
| [`KitGameplay/ResourcePool.h`](../../../ToyKit/include/KitGameplay/ResourcePool.h) | `ResourcePool` | 直接 |
| [`KitGameplay/TargetSelector.h`](../../../ToyKit/include/KitGameplay/TargetSelector.h) | `TargetPolicy`, `TargetSelector` | 直接 |
| [`KitGameplay/TimedRound.h`](../../../ToyKit/include/KitGameplay/TimedRound.h) | `TimedRound` | 直接 |

## KitItem

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitItem/Inventory.h`](../../../ToyKit/include/KitItem/Inventory.h) | `ItemStack`, `Inventory` | 直接 |
| [`KitItem/ItemCatalog.h`](../../../ToyKit/include/KitItem/ItemCatalog.h) | `ItemCatalog` | 個別 |
| [`KitItem/ItemDesc.h`](../../../ToyKit/include/KitItem/ItemDesc.h) | `ItemUseDesc`, `ItemDesc` | 個別 |
| [`KitItem/ItemJson.h`](../../../ToyKit/include/KitItem/ItemJson.h) | — | 直接 |
| [`KitItem/ItemUse.h`](../../../ToyKit/include/KitItem/ItemUse.h) | `ItemUseResult`, `ItemUseReport` | 直接 |

## KitLight

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitLight/LocalLightDesc.h`](../../../ToyKit/include/KitLight/LocalLightDesc.h) | `LocalLightType`, `LocalLightDesc` | 直接 |
| [`KitLight/LocalLightJson.h`](../../../ToyKit/include/KitLight/LocalLightJson.h) | — | 直接 |
| [`KitLight/LocalLightRuntime.h`](../../../ToyKit/include/KitLight/LocalLightRuntime.h) | — | 直接 |

## KitMenu

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitMenu/ActionBar.h`](../../../ToyKit/include/KitMenu/ActionBar.h) | `ActionSlotState`, `ActionSlot`, `ActionBar` | 個別 |
| [`KitMenu/PartyMenu.h`](../../../ToyKit/include/KitMenu/PartyMenu.h) | — | 個別 |

## KitObject

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitObject/EffectActor.h`](../../../ToyKit/include/KitObject/EffectActor.h) | `EffectActor` | 直接 |
| [`KitObject/EffectActorDesc.h`](../../../ToyKit/include/KitObject/EffectActorDesc.h) | `EffectActorDesc` | 直接 |
| [`KitObject/EffectActorJson.h`](../../../ToyKit/include/KitObject/EffectActorJson.h) | — | 直接 |
| [`KitObject/EffectActorRuntime.h`](../../../ToyKit/include/KitObject/EffectActorRuntime.h) | `EffectAttachment` | 直接 |
| [`KitObject/ObjectAsset.h`](../../../ToyKit/include/KitObject/ObjectAsset.h) | `ObjectAsset` | 直接 |
| [`KitObject/ObjectDesc.h`](../../../ToyKit/include/KitObject/ObjectDesc.h) | `ObjectOutline`, `SimpleShadowMode`, `ObjectDesc` | 直接 |
| [`KitObject/ObjectJson.h`](../../../ToyKit/include/KitObject/ObjectJson.h) | — | 直接 |
| [`KitObject/ObjectRuntime.h`](../../../ToyKit/include/KitObject/ObjectRuntime.h) | — | 直接 |
| [`KitObject/SceneCaptureDesc.h`](../../../ToyKit/include/KitObject/SceneCaptureDesc.h) | `CaptureMount`, `CaptureAttachment`, `CaptureCameraDesc`, `SceneCaptureDesc` | 直接 |
| [`KitObject/SceneCaptureJson.h`](../../../ToyKit/include/KitObject/SceneCaptureJson.h) | — | 直接 |
| [`KitObject/SceneCaptureRuntime.h`](../../../ToyKit/include/KitObject/SceneCaptureRuntime.h) | `MountedCapture` | 直接 |
| [`KitObject/StaticObject.h`](../../../ToyKit/include/KitObject/StaticObject.h) | `StaticObject` | 直接 |
| [`KitObject/StaticObjectDesc.h`](../../../ToyKit/include/KitObject/StaticObjectDesc.h) | `StaticObjectDesc` | 直接 |
| [`KitObject/StaticObjectPlacement.h`](../../../ToyKit/include/KitObject/StaticObjectPlacement.h) | `StaticObjectPlacement` | 直接 |

## KitParticle

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitParticle/ParticleCatalog.h`](../../../ToyKit/include/KitParticle/ParticleCatalog.h) | `ParticleCatalog` | 直接 |
| [`KitParticle/ParticleEffectDesc.h`](../../../ToyKit/include/KitParticle/ParticleEffectDesc.h) | `ParticleRef`, `ParticleEffectDesc` | 直接 |
| [`KitParticle/ParticleJson.h`](../../../ToyKit/include/KitParticle/ParticleJson.h) | — | 直接 |
| [`KitParticle/ParticleRuntime.h`](../../../ToyKit/include/KitParticle/ParticleRuntime.h) | — | 直接 |

## KitParty

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitParty/PartyDeployment.h`](../../../ToyKit/include/KitParty/PartyDeployment.h) | `PartyDeployment` | 個別 |
| [`KitParty/PartyRoster.h`](../../../ToyKit/include/KitParty/PartyRoster.h) | `PartyRoster` | 個別 |
| [`KitParty/PartyTarget.h`](../../../ToyKit/include/KitParty/PartyTarget.h) | — | 個別 |

## KitPhase

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitPhase/PhaseController.h`](../../../ToyKit/include/KitPhase/PhaseController.h) | `ObjectiveProgress`, `PhaseController` | 直接 |
| [`KitPhase/PhaseDesc.h`](../../../ToyKit/include/KitPhase/PhaseDesc.h) | `ScenarioResolver`, `SpawnerState`, `NPCState`, `PhaseScenario`, `PhaseTransition`, `PhaseTime`, `PhaseScreen`, `PhaseDefinition`, `PhaseDesc` | 直接 |
| [`KitPhase/PhaseJson.h`](../../../ToyKit/include/KitPhase/PhaseJson.h) | — | 直接 |

## KitPrefab

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitPrefab/Prefab.h`](../../../ToyKit/include/KitPrefab/Prefab.h) | `LifecycleState`, `LifecycleDesc`, `LifecycleEvent`, `Prefab` | 直接 |
| [`KitPrefab/TargetHandle.h`](../../../ToyKit/include/KitPrefab/TargetHandle.h) | `TargetHandle` | 個別 |

## KitProgress

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitProgress/Progress.h`](../../../ToyKit/include/KitProgress/Progress.h) | `Progress` | 個別 |

## KitProjectile

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitProjectile/Projectile.h`](../../../ToyKit/include/KitProjectile/Projectile.h) | `Projectile` | 直接 |
| [`KitProjectile/ProjectileAsset.h`](../../../ToyKit/include/KitProjectile/ProjectileAsset.h) | `ProjectileAsset`, `ProjectileParticles` | 直接 |
| [`KitProjectile/ProjectileBehavior.h`](../../../ToyKit/include/KitProjectile/ProjectileBehavior.h) | `OrbitRates`, `FlightContext`, `ProjectileBehavior` | 個別 |
| [`KitProjectile/ProjectileCreateInfo.h`](../../../ToyKit/include/KitProjectile/ProjectileCreateInfo.h) | `ProjectileCreateInfo` | 直接 |
| [`KitProjectile/ProjectileDesc.h`](../../../ToyKit/include/KitProjectile/ProjectileDesc.h) | `ProjectileMotionDesc`, `OrbitDesc`, `ProjectileImpactDesc`, `ProjectileDesc` | 直接 |
| [`KitProjectile/ProjectileEffect.h`](../../../ToyKit/include/KitProjectile/ProjectileEffect.h) | `ProjectileEffect`, `TargetEffects` | 直接 |
| [`KitProjectile/ProjectileGroup.h`](../../../ToyKit/include/KitProjectile/ProjectileGroup.h) | `OrbitStep`, `GroupBehavior`, `ProjectileGroup` | 直接 |
| [`KitProjectile/ProjectileJson.h`](../../../ToyKit/include/KitProjectile/ProjectileJson.h) | — | 直接 |
| [`KitProjectile/ProjectileMotion.h`](../../../ToyKit/include/KitProjectile/ProjectileMotion.h) | `ProjectileMotion` | 個別 |
| [`KitProjectile/ProjectileResolver.h`](../../../ToyKit/include/KitProjectile/ProjectileResolver.h) | — | 直接 |
| [`KitProjectile/ProjectileShot.h`](../../../ToyKit/include/KitProjectile/ProjectileShot.h) | `ProjectileShot` | 直接 |
| [`KitProjectile/ProjectileShots.h`](../../../ToyKit/include/KitProjectile/ProjectileShots.h) | `ProjectileShots` | 個別 |

## KitQuest

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitQuest/Quest.h`](../../../ToyKit/include/KitQuest/Quest.h) | `QuestObjective`, `QuestProgress` | 個別 |

## KitSave

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitSave/SaveSlot.h`](../../../ToyKit/include/KitSave/SaveSlot.h) | `SaveData` | 個別 |

## KitScenario

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitScenario/CutsceneView.h`](../../../ToyKit/include/KitScenario/CutsceneView.h) | — | 個別 |
| [`KitScenario/DialogueController.h`](../../../ToyKit/include/KitScenario/DialogueController.h) | `DialogueActor`, `DialogueController` | 直接 |
| [`KitScenario/DialogueShot.h`](../../../ToyKit/include/KitScenario/DialogueShot.h) | `DialogueShotDesc`, `DialogueShot` | 直接 |
| [`KitScenario/ScenarioCatalog.h`](../../../ToyKit/include/KitScenario/ScenarioCatalog.h) | `ScenarioCatalog` | 直接 |
| [`KitScenario/ScenarioDesc.h`](../../../ToyKit/include/KitScenario/ScenarioDesc.h) | `ScenarioRoute`, `ScenarioCamera`, `ScenarioLine`, `ScenarioDesc` | 直接 |
| [`KitScenario/ScenarioDocument.h`](../../../ToyKit/include/KitScenario/ScenarioDocument.h) | `ScenarioNode`, `ScenarioDocument` | 直接 |
| [`KitScenario/ScenarioJson.h`](../../../ToyKit/include/KitScenario/ScenarioJson.h) | `ScenarioEntry`, `ResolvedScenarios` | 直接 |
| [`KitScenario/ScenarioPlayer.h`](../../../ToyKit/include/KitScenario/ScenarioPlayer.h) | `ScenarioPlayer` | 直接 |

## KitScene

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitScene/CastActor.h`](../../../ToyKit/include/KitScene/CastActor.h) | `CastActor` | 個別 |
| [`KitScene/EnvironmentAsset.h`](../../../ToyKit/include/KitScene/EnvironmentAsset.h) | `EnvironmentAsset` | 直接 |
| [`KitScene/EnvironmentDesc.h`](../../../ToyKit/include/KitScene/EnvironmentDesc.h) | `SkyType`, `TimeDesc`, `WeatherDesc`, `LightingDesc`, `FogDesc`, `CharacterRenderStyle`, `CharacterRenderOverride`, `CharacterRendering`, `EnvironmentDesc` | 直接 |
| [`KitScene/EnvironmentDocument.h`](../../../ToyKit/include/KitScene/EnvironmentDocument.h) | `EnvironmentDocument` | 直接 |
| [`KitScene/EnvironmentPresetCache.h`](../../../ToyKit/include/KitScene/EnvironmentPresetCache.h) | `EnvironmentPresetCache` | 直接 |
| [`KitScene/EnvironmentRuntime.h`](../../../ToyKit/include/KitScene/EnvironmentRuntime.h) | `EnvironmentRuntime` | 直接 |
| [`KitScene/IScene.h`](../../../ToyKit/include/KitScene/IScene.h) | `PlayerSpawnDesc`, `SceneCheckInput`, `SceneContext`, `SceneReloadScope`, `IScene` | 直接 |
| [`KitScene/PrimitiveDesc.h`](../../../ToyKit/include/KitScene/PrimitiveDesc.h) | `Box`, `Sphere`, `Plane`, `Cylinder`, `Cone`, `Capsule`, `Ring`, `Grid`, `Shape`, `PrimitiveDesc` | 直接 |
| [`KitScene/SceneAudio.h`](../../../ToyKit/include/KitScene/SceneAudio.h) | `SceneAudio` | 直接 |
| [`KitScene/SceneAudioDesc.h`](../../../ToyKit/include/KitScene/SceneAudioDesc.h) | `BGMMode`, `SceneAudioDesc` | 直接 |
| [`KitScene/SceneAudioDocument.h`](../../../ToyKit/include/KitScene/SceneAudioDocument.h) | `SceneAudioDocument` | 直接 |
| [`KitScene/SceneCharacters.h`](../../../ToyKit/include/KitScene/SceneCharacters.h) | `SceneCharacters` | 個別 |
| [`KitScene/SceneDefinitionResolver.h`](../../../ToyKit/include/KitScene/SceneDefinitionResolver.h) | `ResolvedSceneCharacters`, `SceneLayoutAssets`, `SceneObjects`, `SceneDefinitionResolver` | 直接 |
| [`KitScene/SceneDefinitions.h`](../../../ToyKit/include/KitScene/SceneDefinitions.h) | `SceneDefinitions` | 直接 |
| [`KitScene/SceneDiagnostics.h`](../../../ToyKit/include/KitScene/SceneDiagnostics.h) | `SceneLayoutReferences`, `SceneDiagnostics` | 直接 |
| [`KitScene/SceneEditingSession.h`](../../../ToyKit/include/KitScene/SceneEditingSession.h) | `EnvironmentDocuments`, `EnvironmentEditing`, `SceneEditingSession` | 直接 |
| [`KitScene/SceneEnvironment.h`](../../../ToyKit/include/KitScene/SceneEnvironment.h) | `SceneEnvironment` | 直接 |
| [`KitScene/SceneLayoutDesc.h`](../../../ToyKit/include/KitScene/SceneLayoutDesc.h) | `PlacementDesc`, `MarkerRoute`, `MarkerDesc`, `ResolvedMarkerRoute`, `MarkerView`, `PlayArea`, `OceanSettings`, `GroundDesc`, `BackgroundFit`, `Background2DDesc`, `FixedCameraMarkers`, `DialogueStaging`, `DialogueStyle`, `SceneLayoutDesc` | 直接 |
| [`KitScene/SceneLayoutDocument.h`](../../../ToyKit/include/KitScene/SceneLayoutDocument.h) | `SceneLayoutDocument` | 直接 |
| [`KitScene/ScenePostEffect.h`](../../../ToyKit/include/KitScene/ScenePostEffect.h) | `SceneEffectStage`, `ScenePostEffectSettings`, `PostEffectPlayback`, `ScenePostEffect` | 個別 |
| [`KitScene/SceneStage.h`](../../../ToyKit/include/KitScene/SceneStage.h) | `SceneTerrains`, `SceneStage` | 直接 |
| [`KitScene/WeatherNames.h`](../../../ToyKit/include/KitScene/WeatherNames.h) | — | 個別 |

## KitScript

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitScript/LuaEngine.h`](../../../ToyKit/include/KitScript/LuaEngine.h) | `LuaModules`, `LuaLog`, `LuaEngine` | 個別 |

## KitSpawn

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitSpawn/SpawnDifficultyDesc.h`](../../../ToyKit/include/KitSpawn/SpawnDifficultyDesc.h) | `SpawnDifficultyDesc` | 個別 |
| [`KitSpawn/SpawnDifficultyJson.h`](../../../ToyKit/include/KitSpawn/SpawnDifficultyJson.h) | `SpawnDifficultyDocument` | 直接 |
| [`KitSpawn/SpawnGroup.h`](../../../ToyKit/include/KitSpawn/SpawnGroup.h) | `SpawnGroup` | 直接 |
| [`KitSpawn/Spawner.h`](../../../ToyKit/include/KitSpawn/Spawner.h) | `SpawnPointDesc`, `SpawnerDesc`, `DropPoolDesc`, `SpawnChoice`, `DropProgress`, `Spawner` | 直接 |

## KitStudio

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitStudio/AssetCatalog.h`](../../../ToyKit/include/KitStudio/AssetCatalog.h) | `Kind`, `DefinitionKind`, `AssetCatalog` | 個別 |
| [`KitStudio/AssetOperations.h`](../../../ToyKit/include/KitStudio/AssetOperations.h) | `AssetOperations` | 個別 |
| [`KitStudio/AssetReferences.h`](../../../ToyKit/include/KitStudio/AssetReferences.h) | `DefinitionFiles` | 個別 |
| [`KitStudio/BehaviorDraft.h`](../../../ToyKit/include/KitStudio/BehaviorDraft.h) | `BehaviorSaveError`, `BehaviorDraft` | 個別 |
| [`KitStudio/BehaviorIndex.h`](../../../ToyKit/include/KitStudio/BehaviorIndex.h) | `BehaviorIndex` | 個別 |
| [`KitStudio/BehaviorProject.h`](../../../ToyKit/include/KitStudio/BehaviorProject.h) | `BehaviorCatalog`, `BehaviorEdit`, `BehaviorSave`, `BehaviorProject` | 個別 |
| [`KitStudio/DirectionDocument.h`](../../../ToyKit/include/KitStudio/DirectionDocument.h) | `ParallelDesc`, `TrackingDesc`, `ShotDesc`, `CutInteractionRule`, `CutRules`, `CutDesc`, `BattleDesc`, `DirectionDesc`, `DirectionDocument` | 個別 |
| [`KitStudio/DirectorySettings.h`](../../../ToyKit/include/KitStudio/DirectorySettings.h) | `DirectorySettings` | 個別 |
| [`KitStudio/DirectorySettingsJson.h`](../../../ToyKit/include/KitStudio/DirectorySettingsJson.h) | `DirectorySettingsDocument` | 個別 |
| [`KitStudio/EventCatalog.h`](../../../ToyKit/include/KitStudio/EventCatalog.h) | `CatalogReference`, `EventCatalog` | 個別 |
| [`KitStudio/HudDocument.h`](../../../ToyKit/include/KitStudio/HudDocument.h) | `HudDocument` | 個別 |
| [`KitStudio/ItemDocument.h`](../../../ToyKit/include/KitStudio/ItemDocument.h) | `ItemDocument` | 個別 |
| [`KitStudio/MenuDocument.h`](../../../ToyKit/include/KitStudio/MenuDocument.h) | `MenuDocument` | 個別 |
| [`KitStudio/ProjectileDocument.h`](../../../ToyKit/include/KitStudio/ProjectileDocument.h) | `ProjectileDocument` | 個別 |
| [`KitStudio/StandardAssets.h`](../../../ToyKit/include/KitStudio/StandardAssets.h) | `CopyError`, `AssetGroup` | 個別 |
| [`KitStudio/TerrainDocument.h`](../../../ToyKit/include/KitStudio/TerrainDocument.h) | `TerrainDocument` | 直接 |
| [`KitStudio/TerrainMesh.h`](../../../ToyKit/include/KitStudio/TerrainMesh.h) | `TerrainMesh` | 個別 |

## KitTemplate

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitTemplate/ActionRPGSession.h`](../../../ToyKit/include/KitTemplate/ActionRPGSession.h) | `ActionRPGSession` | 個別 |

## KitTerrain

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitTerrain/TerrainDesc.h`](../../../ToyKit/include/KitTerrain/TerrainDesc.h) | `TerrainDesc` | 直接 |
| [`KitTerrain/TerrainJson.h`](../../../ToyKit/include/KitTerrain/TerrainJson.h) | `TerrainSource` | 直接 |
| [`KitTerrain/TerrainRuntime.h`](../../../ToyKit/include/KitTerrain/TerrainRuntime.h) | — | 直接 |

## KitUI

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitUI/DetailListActor.h`](../../../ToyKit/include/KitUI/DetailListActor.h) | `DetailListActor` | 個別 |
| [`KitUI/HUD/ActorHud.h`](../../../ToyKit/include/KitUI/HUD/ActorHud.h) | `ActorHud` | 直接 |
| [`KitUI/HUD/HudBindings.h`](../../../ToyKit/include/KitUI/HUD/HudBindings.h) | `HudImage`, `HudBindings` | 直接 |
| [`KitUI/HUD/HudJson.h`](../../../ToyKit/include/KitUI/HUD/HudJson.h) | `HudAssignment`, `HudLayoutSource` | 直接 |
| [`KitUI/HUD/HudLayoutDesc.h`](../../../ToyKit/include/KitUI/HUD/HudLayoutDesc.h) | `HudSlotType`, `HudMessageStyle`, `HudNineSlice`, `HudMenu`, `HudGaugeSource`, `HudGaugeStyle`, `HudTextShadow`, `HudWidgetStyle`, `HudSlotDesc`, `NameBoardStyle`, `HudNameBoards`, `HudLockOnMarkers`, `HudLayoutDesc` | 個別 |
| [`KitUI/HUD/HudWidgets.h`](../../../ToyKit/include/KitUI/HUD/HudWidgets.h) | `HudGaugeDesc`, `HudGauge` | 直接 |
| [`KitUI/HUD/StandardHud.h`](../../../ToyKit/include/KitUI/HUD/StandardHud.h) | `Entry` | 個別 |
| [`KitUI/Menu.h`](../../../ToyKit/include/KitUI/Menu.h) | `MenuHandler`, `MenuEntry`, `MenuContent`, `MenuSelection`, `MenuContentProvider`, `MenuAction` | 個別 |
| [`KitUI/MenuDesc.h`](../../../ToyKit/include/KitUI/MenuDesc.h) | `MenuActionType`, `MenuItemDesc`, `MenuLayout`, `DynamicMenuDesc`, `MenuDesc` | 個別 |
| [`KitUI/MenuJson.h`](../../../ToyKit/include/KitUI/MenuJson.h) | `MenuTree` | 個別 |
| [`KitUI/PauseMenu.h`](../../../ToyKit/include/KitUI/PauseMenu.h) | `PauseMenuDesc` | 個別 |
| [`KitUI/StandardUI.h`](../../../ToyKit/include/KitUI/StandardUI.h) | `StandardUI`, `ResultDesc` | 直接 |

## ToyKit

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`ToyKit.h`](../../../ToyKit/include/ToyKit.h) | — | 統合 |
