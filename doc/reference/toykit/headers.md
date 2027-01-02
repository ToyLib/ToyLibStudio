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
| [`GearEditor/PhaseMonitor.h`](../../../ToyKitGear/include/GearEditor/PhaseMonitor.h) | `PhaseJump`, `PhaseMonitor` | 個別 |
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

## KitCharacter

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitCharacter/Actions/Combat/AttackAction.h`](../../../ToyKit/include/KitCharacter/Actions/Combat/AttackAction.h) | `AbilityResource`, `AttackSpec`, `AttackAction`, `PlayerMeleeOptions`, `PlayerAttack`, `MagicAction` | 個別 |
| [`KitCharacter/Actions/Combat/CastAction.h`](../../../ToyKit/include/KitCharacter/Actions/Combat/CastAction.h) | `CastAction` | 個別 |
| [`KitCharacter/Actions/Combat/CastPreset.h`](../../../ToyKit/include/KitCharacter/Actions/Combat/CastPreset.h) | `CastWave`, `CastPhase`, `CastProgress` | 個別 |
| [`KitCharacter/Actions/Combat/DodgeAction.h`](../../../ToyKit/include/KitCharacter/Actions/Combat/DodgeAction.h) | `DodgeProgress` | 個別 |
| [`KitCharacter/Actions/Combat/FireProjectileAction.h`](../../../ToyKit/include/KitCharacter/Actions/Combat/FireProjectileAction.h) | `FireProjectileAction` | 個別 |
| [`KitCharacter/Actions/Combat/GuardAction.h`](../../../ToyKit/include/KitCharacter/Actions/Combat/GuardAction.h) | `GuardProgress` | 個別 |
| [`KitCharacter/Actions/Combat/HealAction.h`](../../../ToyKit/include/KitCharacter/Actions/Combat/HealAction.h) | `HealAction` | 個別 |
| [`KitCharacter/Actions/Combat/MeleeAction.h`](../../../ToyKit/include/KitCharacter/Actions/Combat/MeleeAction.h) | `TargetedAttack`, `AreaWarning`, `LeapProgress` | 個別 |
| [`KitCharacter/Asset/CharacterAsset.h`](../../../ToyKit/include/KitCharacter/Asset/CharacterAsset.h) | `PreparedBehavior`, `PreparedBehaviors`, `CharacterTemplate`, `CharacterAsset` | 直接 |
| [`KitCharacter/Asset/CharacterResolver.h`](../../../ToyKit/include/KitCharacter/Asset/CharacterResolver.h) | `CharacterDefinitions`, `ResolvedBehaviorScript`, `CharacterResolver` | 個別 |
| [`KitCharacter/Behavior/BehaviorContextAPI.h`](../../../ToyKit/include/KitCharacter/Behavior/BehaviorContextAPI.h) | `BehaviorContextMethod` | 個別 |
| [`KitCharacter/Behavior/BehaviorData.h`](../../../ToyKit/include/KitCharacter/Behavior/BehaviorData.h) | `FleeSettings`, `CompanionDesc`, `BehaviorArgs`, `ActionBindings`, `StateDefinition`, `AgentSettings`, `ExitStageDesc`, `StateTuning`, `BehaviorParameter` | 個別 |
| [`KitCharacter/Behavior/BehaviorDraft.h`](../../../ToyKit/include/KitCharacter/Behavior/BehaviorDraft.h) | `BehaviorSaveError`, `BehaviorDraft` | 個別 |
| [`KitCharacter/Behavior/BehaviorIndex.h`](../../../ToyKit/include/KitCharacter/Behavior/BehaviorIndex.h) | `BehaviorIndex` | 個別 |
| [`KitCharacter/Behavior/BehaviorJson.h`](../../../ToyKit/include/KitCharacter/Behavior/BehaviorJson.h) | — | 個別 |
| [`KitCharacter/Behavior/BehaviorProject.h`](../../../ToyKit/include/KitCharacter/Behavior/BehaviorProject.h) | `BehaviorCatalog`, `BehaviorEdit`, `BehaviorSave`, `BehaviorProject` | 個別 |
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
| [`KitCharacter/Definition/CharacterDesc.h`](../../../ToyKit/include/KitCharacter/Definition/CharacterDesc.h) | `Collider`, `HurtboxDesc`, `HitboxDesc`, `HitWindow`, `CharacterRole`, `CombatRequirement`, `CharacterLightDesc`, `AppearanceDesc`, `VisionDesc`, `CombatDesc`, `ResourceDesc`, `SkillCategory`, `SkillType`, `SkillSound`, `SkillDesc`, `FlightDesc`, `RushDesc`, `ProjectileAttackDesc`, `CastSeconds`, `CastMotion`, `CastDesc`, `GuardDesc`, `DodgeWindow`, `DodgeDesc`, `PresetActionDesc`, `MeleeApproach`, `WindowMeleeDesc`, `LeapAttackDesc`, `MotionPlayback`, `TargetedMotion`, `PlayMotionDesc`, `ApplyEffectDesc`, `AreaAttackDesc`, `CombatHealDesc`, `ActionBindingDesc`, `MotionTransitionDesc`, `CharacterDesc` | 直接 |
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
| [`KitCore/Application/Audio.h`](../../../ToyKit/include/KitCore/Application/Audio.h) | — | 直接 |
| [`KitCore/Application/GameApplication.h`](../../../ToyKit/include/KitCore/Application/GameApplication.h) | `GameApplication` | 直接 |
| [`KitCore/Application/Icon.h`](../../../ToyKit/include/KitCore/Application/Icon.h) | — | 個別 |
| [`KitCore/Application/KitStateMachine.h`](../../../ToyKit/include/KitCore/Application/KitStateMachine.h) | `KitStateMachine` | 直接 |
| [`KitCore/Flow/FlowDefinition.h`](../../../ToyKit/include/KitCore/Flow/FlowDefinition.h) | `FlowDefinition` | 個別 |
| [`KitCore/Flow/FlowDocument.h`](../../../ToyKit/include/KitCore/Flow/FlowDocument.h) | `FlowDocument` | 個別 |
| [`KitCore/Flow/FlowJson.h`](../../../ToyKit/include/KitCore/Flow/FlowJson.h) | — | 直接 |
| [`KitCore/Flow/FlowProject.h`](../../../ToyKit/include/KitCore/Flow/FlowProject.h) | `ScenePlacements`, `ScenarioTransition`, `FlowScene`, `FlowProject`, `SceneCatalog`, `ScenarioFile`, `PhaseFile` | 個別 |
| [`KitCore/Flow/GameFlow.h`](../../../ToyKit/include/KitCore/Flow/GameFlow.h) | `FlowState`, `GameFlow` | 直接 |
| [`KitCore/Project/DefinitionPaths.h`](../../../ToyKit/include/KitCore/Project/DefinitionPaths.h) | `DefinitionPaths` | 直接 |
| [`KitCore/Project/ProjectDefaults.h`](../../../ToyKit/include/KitCore/Project/ProjectDefaults.h) | `ProjectDefaults` | 直接 |
| [`KitCore/Project/ProjectDefaultsJson.h`](../../../ToyKit/include/KitCore/Project/ProjectDefaultsJson.h) | — | 直接 |
| [`KitCore/Project/ProjectDefinitionResolver.h`](../../../ToyKit/include/KitCore/Project/ProjectDefinitionResolver.h) | `StartupError`, `ProjectDefinitionResolver` | 個別 |
| [`KitCore/Project/ProjectPaths.h`](../../../ToyKit/include/KitCore/Project/ProjectPaths.h) | `ProjectPaths` | 直接 |
| [`KitCore/Save/SaveSlot.h`](../../../ToyKit/include/KitCore/Save/SaveSlot.h) | `SaveData` | 個別 |

## KitEvent

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitEvent/Event.h`](../../../ToyKit/include/KitEvent/Event.h) | `EventSource`, `EventValue`, `EventPayload`, `Event` | 個別 |
| [`KitEvent/EventBus.h`](../../../ToyKit/include/KitEvent/EventBus.h) | `Slot`, `Connection`, `EventBus` | 直接 |
| [`KitEvent/EventCatalog.h`](../../../ToyKit/include/KitEvent/EventCatalog.h) | `CatalogReference`, `EventCatalog` | 個別 |
| [`KitEvent/EventDesc.h`](../../../ToyKit/include/KitEvent/EventDesc.h) | `EventFieldType`, `EventFieldDesc`, `EventEmissionDesc`, `EventDesc` | 個別 |
| [`KitEvent/EventDocument.h`](../../../ToyKit/include/KitEvent/EventDocument.h) | `ProgressKeyDesc`, `EventDocument`, `EventFile`, `EventUse`, `EventReferenceLocation`, `EventReference` | 直接 |
| [`KitEvent/EventFilter.h`](../../../ToyKit/include/KitEvent/EventFilter.h) | `EventFilter` | 直接 |
| [`KitEvent/EventRegistry.h`](../../../ToyKit/include/KitEvent/EventRegistry.h) | `ProgressUpdate`, `ProgressUpdateRules`, `EventRegistry` | 直接 |
| [`KitEvent/EventScope.h`](../../../ToyKit/include/KitEvent/EventScope.h) | `EventScope` | 個別 |
| [`KitEvent/EventTriggerComponent.h`](../../../ToyKit/include/KitEvent/EventTriggerComponent.h) | `EventTriggerComponent` | 直接 |
| [`KitEvent/Events.h`](../../../ToyKit/include/KitEvent/Events.h) | `CollisionEvent`, `GroundedEvent`, `AttackActiveEvent`, `DamageEvent`, `GuardedEvent`, `AttackReceivedEvent`, `AttackHitEvent`, `PlayModeEvent` | 直接 |
| [`KitEvent/SceneSlotDesc.h`](../../../ToyKit/include/KitEvent/SceneSlotDesc.h) | `SourceKind`, `SlotSource`, `SceneSlotDesc` | 直接 |
| [`KitEvent/Signal.h`](../../../ToyKit/include/KitEvent/Signal.h) | `Signal` | 直接 |
| [`KitEvent/StandardEvents.h`](../../../ToyKit/include/KitEvent/StandardEvents.h) | — | 直接 |

## KitGameplay

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitGameplay/Agent/Agent.h`](../../../ToyKit/include/KitGameplay/Agent/Agent.h) | `TypedAgent`, `Agent` | 直接 |
| [`KitGameplay/Agent/AgentPlacement.h`](../../../ToyKit/include/KitGameplay/Agent/AgentPlacement.h) | `AgentPlacement` | 直接 |
| [`KitGameplay/Agent/IAgent.h`](../../../ToyKit/include/KitGameplay/Agent/IAgent.h) | `IAgent` | 個別 |
| [`KitGameplay/Agent/IBehavior.h`](../../../ToyKit/include/KitGameplay/Agent/IBehavior.h) | `IBehavior` | 直接 |
| [`KitGameplay/Cooldown.h`](../../../ToyKit/include/KitGameplay/Cooldown.h) | `Cooldown` | 直接 |
| [`KitGameplay/Encounter/BossEncounter.h`](../../../ToyKit/include/KitGameplay/Encounter/BossEncounter.h) | `BossEncounter` | 個別 |
| [`KitGameplay/Encounter/EnemyWave.h`](../../../ToyKit/include/KitGameplay/Encounter/EnemyWave.h) | `EnemyWave` | 個別 |
| [`KitGameplay/GameplayEffect.h`](../../../ToyKit/include/KitGameplay/GameplayEffect.h) | `GameplayEffectType`, `GameplayEffectDesc`, `Definition`, `Result`, `AppliedEffects`, `Report` | 直接 |
| [`KitGameplay/Interaction/Interaction.h`](../../../ToyKit/include/KitGameplay/Interaction/Interaction.h) | `InteractionDesc`, `InteractionList` | 直接 |
| [`KitGameplay/Interaction/InteractionSpec.h`](../../../ToyKit/include/KitGameplay/Interaction/InteractionSpec.h) | `InteractionKind`, `InteractionSpec` | 直接 |
| [`KitGameplay/Item/Inventory.h`](../../../ToyKit/include/KitGameplay/Item/Inventory.h) | `ItemStack`, `Inventory` | 直接 |
| [`KitGameplay/Item/ItemCatalog.h`](../../../ToyKit/include/KitGameplay/Item/ItemCatalog.h) | `ItemCatalog` | 個別 |
| [`KitGameplay/Item/ItemDesc.h`](../../../ToyKit/include/KitGameplay/Item/ItemDesc.h) | `ItemUseDesc`, `ItemDesc` | 個別 |
| [`KitGameplay/Item/ItemDocument.h`](../../../ToyKit/include/KitGameplay/Item/ItemDocument.h) | `ItemDocument` | 個別 |
| [`KitGameplay/Item/ItemJson.h`](../../../ToyKit/include/KitGameplay/Item/ItemJson.h) | — | 直接 |
| [`KitGameplay/Item/ItemUse.h`](../../../ToyKit/include/KitGameplay/Item/ItemUse.h) | `ItemUseResult`, `ItemUseReport` | 直接 |
| [`KitGameplay/MovementUtil.h`](../../../ToyKit/include/KitGameplay/MovementUtil.h) | — | 直接 |
| [`KitGameplay/Party/PartyDeployment.h`](../../../ToyKit/include/KitGameplay/Party/PartyDeployment.h) | `PartyDeployment` | 個別 |
| [`KitGameplay/Party/PartyRoster.h`](../../../ToyKit/include/KitGameplay/Party/PartyRoster.h) | `PartyRoster` | 個別 |
| [`KitGameplay/Party/PartyTarget.h`](../../../ToyKit/include/KitGameplay/Party/PartyTarget.h) | — | 個別 |
| [`KitGameplay/Progress/Progress.h`](../../../ToyKit/include/KitGameplay/Progress/Progress.h) | `Progress` | 個別 |
| [`KitGameplay/Projectile/Projectile.h`](../../../ToyKit/include/KitGameplay/Projectile/Projectile.h) | `Projectile` | 直接 |
| [`KitGameplay/Projectile/ProjectileAsset.h`](../../../ToyKit/include/KitGameplay/Projectile/ProjectileAsset.h) | `ProjectileAsset`, `ProjectileParticles` | 直接 |
| [`KitGameplay/Projectile/ProjectileBehavior.h`](../../../ToyKit/include/KitGameplay/Projectile/ProjectileBehavior.h) | `OrbitRates`, `FlightContext`, `ProjectileBehavior` | 個別 |
| [`KitGameplay/Projectile/ProjectileCreateInfo.h`](../../../ToyKit/include/KitGameplay/Projectile/ProjectileCreateInfo.h) | `ProjectileCreateInfo` | 直接 |
| [`KitGameplay/Projectile/ProjectileDesc.h`](../../../ToyKit/include/KitGameplay/Projectile/ProjectileDesc.h) | `ProjectileMotionDesc`, `OrbitDesc`, `ProjectileImpactDesc`, `ProjectileDesc` | 直接 |
| [`KitGameplay/Projectile/ProjectileDocument.h`](../../../ToyKit/include/KitGameplay/Projectile/ProjectileDocument.h) | `ProjectileDocument` | 個別 |
| [`KitGameplay/Projectile/ProjectileEffect.h`](../../../ToyKit/include/KitGameplay/Projectile/ProjectileEffect.h) | `ProjectileEffect`, `TargetEffects` | 直接 |
| [`KitGameplay/Projectile/ProjectileGroup.h`](../../../ToyKit/include/KitGameplay/Projectile/ProjectileGroup.h) | `OrbitStep`, `GroupBehavior`, `ProjectileGroup` | 直接 |
| [`KitGameplay/Projectile/ProjectileJson.h`](../../../ToyKit/include/KitGameplay/Projectile/ProjectileJson.h) | — | 直接 |
| [`KitGameplay/Projectile/ProjectileMotion.h`](../../../ToyKit/include/KitGameplay/Projectile/ProjectileMotion.h) | `ProjectileMotion` | 個別 |
| [`KitGameplay/Projectile/ProjectileResolver.h`](../../../ToyKit/include/KitGameplay/Projectile/ProjectileResolver.h) | — | 直接 |
| [`KitGameplay/Projectile/ProjectileShot.h`](../../../ToyKit/include/KitGameplay/Projectile/ProjectileShot.h) | `ProjectileShot` | 直接 |
| [`KitGameplay/Projectile/ProjectileShots.h`](../../../ToyKit/include/KitGameplay/Projectile/ProjectileShots.h) | `ProjectileShots` | 個別 |
| [`KitGameplay/Quest/Quest.h`](../../../ToyKit/include/KitGameplay/Quest/Quest.h) | `QuestObjective`, `QuestProgress` | 個別 |
| [`KitGameplay/ResourcePool.h`](../../../ToyKit/include/KitGameplay/ResourcePool.h) | `ResourcePool` | 直接 |
| [`KitGameplay/Spawn/SpawnDifficultyDesc.h`](../../../ToyKit/include/KitGameplay/Spawn/SpawnDifficultyDesc.h) | `SpawnDifficultyDesc` | 個別 |
| [`KitGameplay/Spawn/SpawnDifficultyJson.h`](../../../ToyKit/include/KitGameplay/Spawn/SpawnDifficultyJson.h) | `SpawnDifficultyDocument` | 直接 |
| [`KitGameplay/Spawn/SpawnGroup.h`](../../../ToyKit/include/KitGameplay/Spawn/SpawnGroup.h) | `SpawnGroup` | 直接 |
| [`KitGameplay/Spawn/Spawner.h`](../../../ToyKit/include/KitGameplay/Spawn/Spawner.h) | `SpawnPointDesc`, `SpawnerDesc`, `DropPoolDesc`, `SpawnChoice`, `DropProgress`, `Spawner` | 直接 |
| [`KitGameplay/TargetSelector.h`](../../../ToyKit/include/KitGameplay/TargetSelector.h) | `TargetPolicy`, `TargetSelector` | 直接 |
| [`KitGameplay/TimedRound.h`](../../../ToyKit/include/KitGameplay/TimedRound.h) | `TimedRound` | 直接 |

## KitScenario

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitScenario/Cutscene/Cutscene.h`](../../../ToyKit/include/KitScenario/Cutscene/Cutscene.h) | `Cutscene` | 個別 |
| [`KitScenario/Cutscene/CutsceneView.h`](../../../ToyKit/include/KitScenario/Cutscene/CutsceneView.h) | — | 個別 |
| [`KitScenario/Cutscene/ShotSequence.h`](../../../ToyKit/include/KitScenario/Cutscene/ShotSequence.h) | `ShotSample`, `ShotPlayback` | 個別 |
| [`KitScenario/Dialogue/DialogueController.h`](../../../ToyKit/include/KitScenario/Dialogue/DialogueController.h) | `DialogueActor`, `DialogueController` | 直接 |
| [`KitScenario/Dialogue/DialogueShot.h`](../../../ToyKit/include/KitScenario/Dialogue/DialogueShot.h) | `DialogueShotDesc`, `DialogueShot` | 直接 |
| [`KitScenario/Direction/DirectionDocument.h`](../../../ToyKit/include/KitScenario/Direction/DirectionDocument.h) | `ParallelDesc`, `TrackingDesc`, `ShotDesc`, `CutInteractionRule`, `CutRules`, `CutDesc`, `BattleDesc`, `DirectionDesc`, `DirectionDocument` | 個別 |
| [`KitScenario/Phase/PhaseController.h`](../../../ToyKit/include/KitScenario/Phase/PhaseController.h) | `ObjectiveProgress`, `PhaseController` | 直接 |
| [`KitScenario/Phase/PhaseDesc.h`](../../../ToyKit/include/KitScenario/Phase/PhaseDesc.h) | `ScenarioResolver`, `SpawnerState`, `NPCState`, `PhaseScenario`, `ProgressCondition`, `PhaseTransition`, `PhaseTime`, `PhaseScreen`, `PhaseDefinition`, `PhaseDesc` | 直接 |
| [`KitScenario/Phase/PhaseHistory.h`](../../../ToyKit/include/KitScenario/Phase/PhaseHistory.h) | `PhaseRouteState`, `PhaseSnapshot`, `PhaseDecision`, `PhaseRecord`, `PhaseHistory` | 個別 |
| [`KitScenario/Phase/PhaseJson.h`](../../../ToyKit/include/KitScenario/Phase/PhaseJson.h) | — | 直接 |
| [`KitScenario/ScenarioCatalog.h`](../../../ToyKit/include/KitScenario/ScenarioCatalog.h) | `ScenarioCatalog` | 直接 |
| [`KitScenario/ScenarioDesc.h`](../../../ToyKit/include/KitScenario/ScenarioDesc.h) | `ScenarioRoute`, `ScenarioSelection`, `ScenarioTrace`, `ScenarioCamera`, `ScenarioLine`, `ScenarioDesc` | 直接 |
| [`KitScenario/ScenarioDocument.h`](../../../ToyKit/include/KitScenario/ScenarioDocument.h) | `ScenarioNode`, `ScenarioDocument` | 直接 |
| [`KitScenario/ScenarioJson.h`](../../../ToyKit/include/KitScenario/ScenarioJson.h) | `ScenarioEntry`, `ResolvedScenarios` | 直接 |
| [`KitScenario/ScenarioPlayer.h`](../../../ToyKit/include/KitScenario/ScenarioPlayer.h) | `ScenarioPlayer` | 直接 |

## KitScene

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitScene/Audio/SceneAudio.h`](../../../ToyKit/include/KitScene/Audio/SceneAudio.h) | `SceneAudio` | 直接 |
| [`KitScene/Audio/SceneAudioDesc.h`](../../../ToyKit/include/KitScene/Audio/SceneAudioDesc.h) | `BGMMode`, `SceneAudioDesc` | 直接 |
| [`KitScene/Audio/SceneAudioDocument.h`](../../../ToyKit/include/KitScene/Audio/SceneAudioDocument.h) | `SceneAudioDocument` | 直接 |
| [`KitScene/CastActor.h`](../../../ToyKit/include/KitScene/CastActor.h) | `CastActor` | 個別 |
| [`KitScene/Environment/EnvironmentAsset.h`](../../../ToyKit/include/KitScene/Environment/EnvironmentAsset.h) | `EnvironmentAsset` | 直接 |
| [`KitScene/Environment/EnvironmentDesc.h`](../../../ToyKit/include/KitScene/Environment/EnvironmentDesc.h) | `SkyType`, `TimeDesc`, `WeatherDesc`, `LightingDesc`, `FogDesc`, `MeshRenderStyle`, `MeshRenderOverride`, `MeshRendering`, `EnvironmentDesc` | 直接 |
| [`KitScene/Environment/EnvironmentDocument.h`](../../../ToyKit/include/KitScene/Environment/EnvironmentDocument.h) | `EnvironmentDocument` | 直接 |
| [`KitScene/Environment/EnvironmentPresetCache.h`](../../../ToyKit/include/KitScene/Environment/EnvironmentPresetCache.h) | `EnvironmentPresetCache` | 直接 |
| [`KitScene/Environment/EnvironmentRuntime.h`](../../../ToyKit/include/KitScene/Environment/EnvironmentRuntime.h) | `EnvironmentRuntime` | 直接 |
| [`KitScene/Environment/SceneEnvironment.h`](../../../ToyKit/include/KitScene/Environment/SceneEnvironment.h) | `SceneEnvironment` | 直接 |
| [`KitScene/Environment/ScenePostEffect.h`](../../../ToyKit/include/KitScene/Environment/ScenePostEffect.h) | `SceneEffectStage`, `ScenePostEffectSettings`, `PostEffectPlayback`, `ScenePostEffect` | 個別 |
| [`KitScene/Environment/WeatherNames.h`](../../../ToyKit/include/KitScene/Environment/WeatherNames.h) | — | 個別 |
| [`KitScene/IScene.h`](../../../ToyKit/include/KitScene/IScene.h) | `PlayerSpawnDesc`, `SceneCheckInput`, `SceneContext`, `SceneReloadScope`, `IScene` | 直接 |
| [`KitScene/Layout/PrimitiveDesc.h`](../../../ToyKit/include/KitScene/Layout/PrimitiveDesc.h) | `Box`, `Sphere`, `Plane`, `Cylinder`, `Cone`, `Capsule`, `Ring`, `Grid`, `Shape`, `PrimitiveDesc` | 直接 |
| [`KitScene/Layout/SceneLayoutDesc.h`](../../../ToyKit/include/KitScene/Layout/SceneLayoutDesc.h) | `PlacementDesc`, `MarkerRoute`, `MarkerDesc`, `ResolvedMarkerRoute`, `MarkerView`, `PlayArea`, `OceanSettings`, `GroundDesc`, `BackgroundFit`, `Background2DDesc`, `FixedCameraMarkers`, `DialogueStaging`, `DialogueStyle`, `SceneLayoutDesc` | 直接 |
| [`KitScene/Layout/SceneLayoutDocument.h`](../../../ToyKit/include/KitScene/Layout/SceneLayoutDocument.h) | `SceneLayoutDocument` | 直接 |
| [`KitScene/SceneCharacters.h`](../../../ToyKit/include/KitScene/SceneCharacters.h) | `SceneCharacters` | 個別 |
| [`KitScene/SceneDefinitionResolver.h`](../../../ToyKit/include/KitScene/SceneDefinitionResolver.h) | `ResolvedSceneCharacters`, `SceneLayoutAssets`, `SceneObjects`, `SceneDefinitionResolver` | 直接 |
| [`KitScene/SceneDefinitions.h`](../../../ToyKit/include/KitScene/SceneDefinitions.h) | `SceneDefinitions` | 直接 |
| [`KitScene/SceneDiagnostics.h`](../../../ToyKit/include/KitScene/SceneDiagnostics.h) | `SceneLayoutReferences`, `SceneDiagnostics` | 直接 |
| [`KitScene/SceneEditingSession.h`](../../../ToyKit/include/KitScene/SceneEditingSession.h) | `EnvironmentDocuments`, `EnvironmentEditing`, `SceneEditingSession` | 直接 |
| [`KitScene/Stage/SceneStage.h`](../../../ToyKit/include/KitScene/Stage/SceneStage.h) | `SceneTerrains`, `SceneStage` | 直接 |

## KitScript

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitScript/LuaEngine.h`](../../../ToyKit/include/KitScript/LuaEngine.h) | `LuaModules`, `LuaLog`, `LuaEngine` | 個別 |
| [`KitScript/LuaSourceCache.h`](../../../ToyKit/include/KitScript/LuaSourceCache.h) | `LuaSourceCache` | 個別 |

## KitStudio

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitStudio/Asset/AssetCatalog.h`](../../../ToyKit/include/KitStudio/Asset/AssetCatalog.h) | `Kind`, `DefinitionKind`, `AssetCatalog` | 個別 |
| [`KitStudio/Asset/AssetOperations.h`](../../../ToyKit/include/KitStudio/Asset/AssetOperations.h) | `AssetOperations` | 個別 |
| [`KitStudio/Asset/AssetReferences.h`](../../../ToyKit/include/KitStudio/Asset/AssetReferences.h) | `DefinitionFiles` | 個別 |
| [`KitStudio/Asset/StandardAssets.h`](../../../ToyKit/include/KitStudio/Asset/StandardAssets.h) | `CopyError`, `AssetGroup` | 個別 |
| [`KitStudio/Settings/DirectorySettings.h`](../../../ToyKit/include/KitStudio/Settings/DirectorySettings.h) | `DirectorySettings` | 個別 |
| [`KitStudio/Settings/DirectorySettingsJson.h`](../../../ToyKit/include/KitStudio/Settings/DirectorySettingsJson.h) | `DirectorySettingsDocument` | 個別 |

## KitTemplate

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitTemplate/ActionRPGSession.h`](../../../ToyKit/include/KitTemplate/ActionRPGSession.h) | `ActionRPGSession` | 個別 |

## KitUI

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitUI/HUD/ActorHud.h`](../../../ToyKit/include/KitUI/HUD/ActorHud.h) | `ActorHud` | 直接 |
| [`KitUI/HUD/HudBindings.h`](../../../ToyKit/include/KitUI/HUD/HudBindings.h) | `HudImage`, `HudBindings` | 直接 |
| [`KitUI/HUD/HudDocument.h`](../../../ToyKit/include/KitUI/HUD/HudDocument.h) | `HudDocument` | 個別 |
| [`KitUI/HUD/HudJson.h`](../../../ToyKit/include/KitUI/HUD/HudJson.h) | `HudAssignment`, `HudLayoutSource` | 直接 |
| [`KitUI/HUD/HudLayoutDesc.h`](../../../ToyKit/include/KitUI/HUD/HudLayoutDesc.h) | `HudSlotType`, `HudMessageStyle`, `HudNineSlice`, `HudMenu`, `HudGaugeSource`, `HudGaugeStyle`, `HudTextShadow`, `HudWidgetStyle`, `HudSlotDesc`, `NameBoardStyle`, `HudNameBoards`, `HudLockOnMarkers`, `HudLayoutDesc` | 個別 |
| [`KitUI/HUD/HudWidgets.h`](../../../ToyKit/include/KitUI/HUD/HudWidgets.h) | `HudGaugeDesc`, `HudGauge` | 直接 |
| [`KitUI/HUD/StandardHud.h`](../../../ToyKit/include/KitUI/HUD/StandardHud.h) | `Entry` | 個別 |
| [`KitUI/Menu/ActionBar.h`](../../../ToyKit/include/KitUI/Menu/ActionBar.h) | `ActionSlotState`, `ActionSlot`, `ActionBar` | 個別 |
| [`KitUI/Menu/Menu.h`](../../../ToyKit/include/KitUI/Menu/Menu.h) | `MenuHandler`, `MenuEntry`, `MenuContent`, `MenuSelection`, `MenuContentProvider`, `MenuAction` | 個別 |
| [`KitUI/Menu/MenuDesc.h`](../../../ToyKit/include/KitUI/Menu/MenuDesc.h) | `MenuActionType`, `MenuItemDesc`, `MenuLayout`, `DynamicMenuDesc`, `MenuDesc` | 個別 |
| [`KitUI/Menu/MenuDocument.h`](../../../ToyKit/include/KitUI/Menu/MenuDocument.h) | `MenuDocument` | 個別 |
| [`KitUI/Menu/MenuJson.h`](../../../ToyKit/include/KitUI/Menu/MenuJson.h) | `MenuTree` | 個別 |
| [`KitUI/Menu/PartyMenu.h`](../../../ToyKit/include/KitUI/Menu/PartyMenu.h) | — | 個別 |
| [`KitUI/Menu/PauseMenu.h`](../../../ToyKit/include/KitUI/Menu/PauseMenu.h) | `PauseMenuDesc` | 個別 |
| [`KitUI/StandardUI.h`](../../../ToyKit/include/KitUI/StandardUI.h) | `StandardUI`, `ResultDesc` | 直接 |
| [`KitUI/Widgets/DetailListActor.h`](../../../ToyKit/include/KitUI/Widgets/DetailListActor.h) | `DetailListActor` | 個別 |

## KitWorld

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`KitWorld/Capture/SceneCaptureDesc.h`](../../../ToyKit/include/KitWorld/Capture/SceneCaptureDesc.h) | `CaptureMount`, `CaptureAttachment`, `CaptureCameraDesc`, `SceneCaptureDesc` | 直接 |
| [`KitWorld/Capture/SceneCaptureJson.h`](../../../ToyKit/include/KitWorld/Capture/SceneCaptureJson.h) | — | 直接 |
| [`KitWorld/Capture/SceneCaptureRuntime.h`](../../../ToyKit/include/KitWorld/Capture/SceneCaptureRuntime.h) | `MountedCapture` | 直接 |
| [`KitWorld/Effect/EffectActor.h`](../../../ToyKit/include/KitWorld/Effect/EffectActor.h) | `EffectActor` | 直接 |
| [`KitWorld/Effect/EffectActorDesc.h`](../../../ToyKit/include/KitWorld/Effect/EffectActorDesc.h) | `EffectActorDesc` | 直接 |
| [`KitWorld/Effect/EffectActorJson.h`](../../../ToyKit/include/KitWorld/Effect/EffectActorJson.h) | — | 直接 |
| [`KitWorld/Effect/EffectActorRuntime.h`](../../../ToyKit/include/KitWorld/Effect/EffectActorRuntime.h) | `EffectAttachment` | 直接 |
| [`KitWorld/Light/LocalLightDesc.h`](../../../ToyKit/include/KitWorld/Light/LocalLightDesc.h) | `LocalLightType`, `LocalLightDesc` | 直接 |
| [`KitWorld/Light/LocalLightJson.h`](../../../ToyKit/include/KitWorld/Light/LocalLightJson.h) | — | 直接 |
| [`KitWorld/Light/LocalLightRuntime.h`](../../../ToyKit/include/KitWorld/Light/LocalLightRuntime.h) | — | 直接 |
| [`KitWorld/Object/ObjectAsset.h`](../../../ToyKit/include/KitWorld/Object/ObjectAsset.h) | `ObjectAsset` | 直接 |
| [`KitWorld/Object/ObjectDesc.h`](../../../ToyKit/include/KitWorld/Object/ObjectDesc.h) | `ObjectOutline`, `SimpleShadowMode`, `ObjectDesc` | 直接 |
| [`KitWorld/Object/ObjectJson.h`](../../../ToyKit/include/KitWorld/Object/ObjectJson.h) | — | 直接 |
| [`KitWorld/Object/ObjectRuntime.h`](../../../ToyKit/include/KitWorld/Object/ObjectRuntime.h) | — | 直接 |
| [`KitWorld/Object/StaticObject.h`](../../../ToyKit/include/KitWorld/Object/StaticObject.h) | `StaticObject` | 直接 |
| [`KitWorld/Object/StaticObjectDesc.h`](../../../ToyKit/include/KitWorld/Object/StaticObjectDesc.h) | `StaticObjectDesc` | 直接 |
| [`KitWorld/Object/StaticObjectPlacement.h`](../../../ToyKit/include/KitWorld/Object/StaticObjectPlacement.h) | `StaticObjectPlacement` | 直接 |
| [`KitWorld/Particle/ParticleCatalog.h`](../../../ToyKit/include/KitWorld/Particle/ParticleCatalog.h) | `ParticleCatalog` | 直接 |
| [`KitWorld/Particle/ParticleEffectDesc.h`](../../../ToyKit/include/KitWorld/Particle/ParticleEffectDesc.h) | `ParticleRef`, `ParticleEffectDesc` | 直接 |
| [`KitWorld/Particle/ParticleJson.h`](../../../ToyKit/include/KitWorld/Particle/ParticleJson.h) | — | 直接 |
| [`KitWorld/Particle/ParticleRuntime.h`](../../../ToyKit/include/KitWorld/Particle/ParticleRuntime.h) | — | 直接 |
| [`KitWorld/Prefab/Prefab.h`](../../../ToyKit/include/KitWorld/Prefab/Prefab.h) | `LifecycleState`, `LifecycleDesc`, `LifecycleEvent`, `Prefab` | 直接 |
| [`KitWorld/Prefab/TargetHandle.h`](../../../ToyKit/include/KitWorld/Prefab/TargetHandle.h) | `TargetHandle` | 個別 |
| [`KitWorld/Terrain/TerrainDesc.h`](../../../ToyKit/include/KitWorld/Terrain/TerrainDesc.h) | `TerrainDesc` | 直接 |
| [`KitWorld/Terrain/TerrainDocument.h`](../../../ToyKit/include/KitWorld/Terrain/TerrainDocument.h) | `TerrainDocument` | 直接 |
| [`KitWorld/Terrain/TerrainJson.h`](../../../ToyKit/include/KitWorld/Terrain/TerrainJson.h) | `TerrainSource` | 直接 |
| [`KitWorld/Terrain/TerrainMesh.h`](../../../ToyKit/include/KitWorld/Terrain/TerrainMesh.h) | `TerrainMesh` | 個別 |
| [`KitWorld/Terrain/TerrainRuntime.h`](../../../ToyKit/include/KitWorld/Terrain/TerrainRuntime.h) | — | 直接 |

## ToyKit

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`ToyKit.h`](../../../ToyKit/include/ToyKit.h) | — | 統合 |
