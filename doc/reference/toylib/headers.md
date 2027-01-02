# ToyLib 宣言索引

[機能別の説明](README.md)

`tools/Scripts/manual_index.py` で更新します。型名はファイル内の宣言を探す手掛かりです。自由関数やメンバー、条件付き宣言の詳細はヘッダーを開いてください。
統合は入口、直接はその include 先、個別はその他のヘッダーです。内部用の型も含みます。


## Animation

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`Animation/AnimFlags.h`](../../../ToyLib/include/Animation/AnimFlags.h) | `AnimFlags` | 個別 |
| [`Animation/AnimationPlayer.h`](../../../ToyLib/include/Animation/AnimationPlayer.h) | `OnceOptions`, `AnimationTransition`, `PlaybackState`, `PoseBlender`, `AnimationPlayer` | 直接 |
| [`Animation/Skeleton.h`](../../../ToyLib/include/Animation/Skeleton.h) | `Skeleton`, `LocalTransform`, `LocalPose`, `SkinningPalette`, `AnimationSampler`, `SkeletonEvaluator` | 個別 |

## Asset

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`Asset/Animation/AnimationClip.h`](../../../ToyLib/include/Asset/Animation/AnimationClip.h) | `AnimationClip` | 直接 |
| [`Asset/AssetCache.h`](../../../ToyLib/include/Asset/AssetCache.h) | `CacheStats`, `TextureSource`, `AssetCache` | 個別 |
| [`Asset/AssetManager.h`](../../../ToyLib/include/Asset/AssetManager.h) | `AssetStats`, `AssetManager` | 直接 |
| [`Asset/AssetMountTable.h`](../../../ToyLib/include/Asset/AssetMountTable.h) | `AssetMountTable` | 個別 |
| [`Asset/Audio/Music.h`](../../../ToyLib/include/Asset/Audio/Music.h) | `MusicDecoder`, `Music` | 直接 |
| [`Asset/Audio/SoundEffect.h`](../../../ToyLib/include/Asset/Audio/SoundEffect.h) | `SoundEffect` | 直接 |
| [`Asset/Font/TextFont.h`](../../../ToyLib/include/Asset/Font/TextFont.h) | `TextFont` | 直接 |
| [`Asset/Geometry/Bone.h`](../../../ToyLib/include/Asset/Geometry/Bone.h) | `VertexBoneData` | 直接 |
| [`Asset/Geometry/GL/GLVertexArrayBackend.h`](../../../ToyLib/include/Asset/Geometry/GL/GLVertexArrayBackend.h) | `GLVertexArrayBackend` | 個別 |
| [`Asset/Geometry/IVertexArrayBackend.h`](../../../ToyLib/include/Asset/Geometry/IVertexArrayBackend.h) | `IVertexArrayBackend` | 個別 |
| [`Asset/Geometry/Mesh.h`](../../../ToyLib/include/Asset/Geometry/Mesh.h) | `Mesh` | 直接 |
| [`Asset/Geometry/Polygon.h`](../../../ToyLib/include/Asset/Geometry/Polygon.h) | `Polygon`, `Cube` | 直接 |
| [`Asset/Geometry/PrimitiveCache.h`](../../../ToyLib/include/Asset/Geometry/PrimitiveCache.h) | `Shape`, `PrimitiveSpec`, `PrimitiveCache` | 個別 |
| [`Asset/Geometry/PrimitiveGeometry.h`](../../../ToyLib/include/Asset/Geometry/PrimitiveGeometry.h) | `DiskGeometry`, `TetrahedronGeometry` | 直接 |
| [`Asset/Geometry/PrimitiveMesh.h`](../../../ToyLib/include/Asset/Geometry/PrimitiveMesh.h) | `PrimitiveMesh`, `RingUV` | 直接 |
| [`Asset/Geometry/VK/VKVertexArrayBackend.h`](../../../ToyLib/include/Asset/Geometry/VK/VKVertexArrayBackend.h) | `VKVertexArrayBackend` | 個別 |
| [`Asset/Geometry/VertexArray.h`](../../../ToyLib/include/Asset/Geometry/VertexArray.h) | `VertexArray` | 直接 |
| [`Asset/Material/ITextureGPU.h`](../../../ToyLib/include/Asset/Material/ITextureGPU.h) | `ITextureGPU` | 個別 |
| [`Asset/Material/Material.h`](../../../ToyLib/include/Asset/Material/Material.h) | `Material` | 直接 |
| [`Asset/Material/Texture.h`](../../../ToyLib/include/Asset/Material/Texture.h) | `Rgba8`, `Texture` | 直接 |

## Audio

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`Audio/AudioSystem.h`](../../../ToyLib/include/Audio/AudioSystem.h) | `AudioStats`, `MusicLayer`, `MusicParams`, `SoundParams`, `AudioSystem` | 直接 |
| [`Audio/SoundComponent.h`](../../../ToyLib/include/Audio/SoundComponent.h) | `SoundComponent` | 直接 |

## Camera

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`Camera/CameraAirYController.h`](../../../ToyLib/include/Camera/CameraAirYController.h) | `CameraAirYController` | 個別 |
| [`Camera/CameraComponent.h`](../../../ToyLib/include/Camera/CameraComponent.h) | `CameraComponent` | 直接 |
| [`Camera/CameraFloorComponent.h`](../../../ToyLib/include/Camera/CameraFloorComponent.h) | `CameraFloorComponent` | 直接 |
| [`Camera/CameraManager.h`](../../../ToyLib/include/Camera/CameraManager.h) | `CameraManager` | 直接 |
| [`Camera/CameraPose.h`](../../../ToyLib/include/Camera/CameraPose.h) | `CameraPose` | 個別 |
| [`Camera/CameraRegistry.h`](../../../ToyLib/include/Camera/CameraRegistry.h) | `CameraHandle`, `CameraRegistry` | 個別 |
| [`Camera/CameraTransition.h`](../../../ToyLib/include/Camera/CameraTransition.h) | `CameraTransition` | 直接 |
| [`Camera/FixedCameraComponent.h`](../../../ToyLib/include/Camera/FixedCameraComponent.h) | `FixedCameraComponent` | 直接 |
| [`Camera/FollowCameraComponent.h`](../../../ToyLib/include/Camera/FollowCameraComponent.h) | `SpringSettings`, `FollowCameraComponent` | 直接 |
| [`Camera/OrbitCameraComponent.h`](../../../ToyLib/include/Camera/OrbitCameraComponent.h) | `OrbitCameraComponent` | 直接 |
| [`Camera/TrackingCameraComponent.h`](../../../ToyLib/include/Camera/TrackingCameraComponent.h) | `TrackingCameraComponent` | 個別 |

## Engine

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`Engine/Core/Actor.h`](../../../ToyLib/include/Engine/Core/Actor.h) | `ActorHandle`, `Actor`, `StandaloneActor` | 直接 |
| [`Engine/Core/ActorManager.h`](../../../ToyLib/include/Engine/Core/ActorManager.h) | `ActorManager` | 直接 |
| [`Engine/Core/Application.h`](../../../ToyLib/include/Engine/Core/Application.h) | `SimulationMode`, `Application` | 直接 |
| [`Engine/Core/ApplicationEntry.h`](../../../ToyLib/include/Engine/Core/ApplicationEntry.h) | `LaunchMode`, `LaunchOptions` | 直接 |
| [`Engine/Core/Component.h`](../../../ToyLib/include/Engine/Core/Component.h) | `Component` | 直接 |
| [`Engine/Core/ComponentCollection.h`](../../../ToyLib/include/Engine/Core/ComponentCollection.h) | `ComponentCollection` | 個別 |
| [`Engine/Core/IApplicationUI.h`](../../../ToyLib/include/Engine/Core/IApplicationUI.h) | `IApplicationUI` | 個別 |
| [`Engine/Core/StartupSettings.h`](../../../ToyLib/include/Engine/Core/StartupSettings.h) | `StartupSettings` | 個別 |
| [`Engine/Core/Transform.h`](../../../ToyLib/include/Engine/Core/Transform.h) | `Transform` | 個別 |
| [`Engine/Developer/DebugDraw.h`](../../../ToyLib/include/Engine/Developer/DebugDraw.h) | `DebugDraw` | 直接 |
| [`Engine/Developer/DebugDrawActor.h`](../../../ToyLib/include/Engine/Developer/DebugDrawActor.h) | `DebugDrawActor` | 直接 |
| [`Engine/Developer/DebugDrawComponent.h`](../../../ToyLib/include/Engine/Developer/DebugDrawComponent.h) | `DebugDrawComponent` | 直接 |
| [`Engine/Developer/DebugDrawSystem.h`](../../../ToyLib/include/Engine/Developer/DebugDrawSystem.h) | `DebugLine`, `DebugDrawSystem` | 直接 |
| [`Engine/Developer/DebugStats.h`](../../../ToyLib/include/Engine/Developer/DebugStats.h) | `DebugStats` | 個別 |
| [`Engine/Developer/DebugWireframeComponent.h`](../../../ToyLib/include/Engine/Developer/DebugWireframeComponent.h) | `DebugWireframeComponent` | 個別 |
| [`Engine/Developer/SensorGuide.h`](../../../ToyLib/include/Engine/Developer/SensorGuide.h) | — | 個別 |
| [`Engine/Runtime/SingleInstance.h`](../../../ToyLib/include/Engine/Runtime/SingleInstance.h) | `SingleInstance` | 直接 |

## Environment

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`Environment/EnvironmentState.h`](../../../ToyLib/include/Environment/EnvironmentState.h) | `SpaceDomeSettings`, `SkyMode`, `LightingMode`, `EnvironmentSettings`, `EnvironmentState` | 個別 |
| [`Environment/EnvironmentSystem.h`](../../../ToyLib/include/Environment/EnvironmentSystem.h) | `EnvironmentSnapshot`, `EnvironmentSystem` | 直接 |
| [`Environment/GroundPlaneComponent.h`](../../../ToyLib/include/Environment/GroundPlaneComponent.h) | `GroundPlanePlacement`, `GroundPlaneComponent` | 直接 |
| [`Environment/OceanComponent.h`](../../../ToyLib/include/Environment/OceanComponent.h) | `OceanComponent` | 直接 |
| [`Environment/OceanHeightMap.h`](../../../ToyLib/include/Environment/OceanHeightMap.h) | `OceanHeightMap` | 直接 |
| [`Environment/OceanShoreSettings.h`](../../../ToyLib/include/Environment/OceanShoreSettings.h) | `OceanShoreSettings` | 個別 |
| [`Environment/SkyDomeComponent.h`](../../../ToyLib/include/Environment/SkyDomeComponent.h) | `SkyDomeComponent` | 直接 |
| [`Environment/SkyDomeMeshGenerator.h`](../../../ToyLib/include/Environment/SkyDomeMeshGenerator.h) | — | 直接 |
| [`Environment/SpaceDomeComponent.h`](../../../ToyLib/include/Environment/SpaceDomeComponent.h) | `SpaceDomeComponent` | 直接 |
| [`Environment/TerrainData.h`](../../../ToyLib/include/Environment/TerrainData.h) | `TerrainData` | 個別 |
| [`Environment/TimeOfDaySystem.h`](../../../ToyLib/include/Environment/TimeOfDaySystem.h) | `GameTime`, `TimeOfDaySystem` | 直接 |
| [`Environment/WeatherDomeComponent.h`](../../../ToyLib/include/Environment/WeatherDomeComponent.h) | `WeatherDomeComponent` | 個別 |
| [`Environment/WeatherDomeParams.h`](../../../ToyLib/include/Environment/WeatherDomeParams.h) | `WeatherDomeParams` | 個別 |
| [`Environment/WeatherOverlayComponent.h`](../../../ToyLib/include/Environment/WeatherOverlayComponent.h) | `WeatherOverlayComponent` | 個別 |
| [`Environment/WeatherTransition.h`](../../../ToyLib/include/Environment/WeatherTransition.h) | `WeatherTransition` | 個別 |
| [`Environment/WeatherTypes.h`](../../../ToyLib/include/Environment/WeatherTypes.h) | `WeatherType` | 個別 |

## Graphics

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`Graphics/Billboard/BillboardComponent.h`](../../../ToyLib/include/Graphics/Billboard/BillboardComponent.h) | `BillboardComponent` | 直接 |
| [`Graphics/Billboard/BillboardTypes.h`](../../../ToyLib/include/Graphics/Billboard/BillboardTypes.h) | `BillboardFacing`, `BillboardShading`, `BillboardPivot` | 個別 |
| [`Graphics/Billboard/NameBoardDistance.h`](../../../ToyLib/include/Graphics/Billboard/NameBoardDistance.h) | `NameBoardDistance` | 個別 |
| [`Graphics/Billboard/TextBillboardComponent.h`](../../../ToyLib/include/Graphics/Billboard/TextBillboardComponent.h) | `TextBillboardComponent` | 直接 |
| [`Graphics/Effect/ComputeProgramComponent.h`](../../../ToyLib/include/Graphics/Effect/ComputeProgramComponent.h) | `ComputeStorage`, `ComputeProgramComponent` | 個別 |
| [`Graphics/Effect/GLParticleBackend.h`](../../../ToyLib/include/Graphics/Effect/GLParticleBackend.h) | `GLParticleBackend` | 個別 |
| [`Graphics/Effect/IParticleBackend.h`](../../../ToyLib/include/Graphics/Effect/IParticleBackend.h) | `IParticleBackend` | 個別 |
| [`Graphics/Effect/ParticleComponent.h`](../../../ToyLib/include/Graphics/Effect/ParticleComponent.h) | `ParticleComponent` | 直接 |
| [`Graphics/Effect/ParticleDesc.h`](../../../ToyLib/include/Graphics/Effect/ParticleDesc.h) | `ParticleMode`, `ParticleDesc` | 個別 |
| [`Graphics/Effect/ParticleEmitter.h`](../../../ToyLib/include/Graphics/Effect/ParticleEmitter.h) | `ParticleState`, `ParticleFrameParams`, `ParticleEmitter` | 個別 |
| [`Graphics/Effect/PointCloudComponent.h`](../../../ToyLib/include/Graphics/Effect/PointCloudComponent.h) | `CloudPoint`, `PointStream`, `PointCloudComponent` | 個別 |
| [`Graphics/Effect/PointComputeComponent.h`](../../../ToyLib/include/Graphics/Effect/PointComputeComponent.h) | `PointComputeComponent` | 個別 |
| [`Graphics/Effect/PulseComponent.h`](../../../ToyLib/include/Graphics/Effect/PulseComponent.h) | `PulseComponent` | 直接 |
| [`Graphics/Effect/RenderSurfaceComponent.h`](../../../ToyLib/include/Graphics/Effect/RenderSurfaceComponent.h) | `RenderSurfaceComponent` | 直接 |
| [`Graphics/Effect/SceneCaptureComponent.h`](../../../ToyLib/include/Graphics/Effect/SceneCaptureComponent.h) | `SceneCaptureComponent` | 直接 |
| [`Graphics/Effect/SceneCaptureTypes.h`](../../../ToyLib/include/Graphics/Effect/SceneCaptureTypes.h) | `CaptureMode`, `SurfaceInfo`, `SurfaceMode` | 個別 |
| [`Graphics/Effect/VKParticleBackend.h`](../../../ToyLib/include/Graphics/Effect/VKParticleBackend.h) | `VKParticleBackend` | 個別 |
| [`Graphics/Effect/VKSimulationBuffers.h`](../../../ToyLib/include/Graphics/Effect/VKSimulationBuffers.h) | `VKSimulationBuffers` | 個別 |
| [`Graphics/Light/PointLightComponent.h`](../../../ToyLib/include/Graphics/Light/PointLightComponent.h) | `PointLightComponent` | 直接 |
| [`Graphics/Light/SpotLightComponent.h`](../../../ToyLib/include/Graphics/Light/SpotLightComponent.h) | `SpotLightComponent` | 直接 |
| [`Graphics/Mesh/MeshComponent.h`](../../../ToyLib/include/Graphics/Mesh/MeshComponent.h) | `MeshComponent` | 直接 |
| [`Graphics/Mesh/PrimitiveComponent.h`](../../../ToyLib/include/Graphics/Mesh/PrimitiveComponent.h) | `PrimitiveComponent` | 直接 |
| [`Graphics/Mesh/PrimitiveDrawMode.h`](../../../ToyLib/include/Graphics/Mesh/PrimitiveDrawMode.h) | `PrimitiveDrawMode` | 個別 |
| [`Graphics/Mesh/SkeletalMeshComponent.h`](../../../ToyLib/include/Graphics/Mesh/SkeletalMeshComponent.h) | `TrailStyle`, `SkeletalMeshComponent` | 直接 |
| [`Graphics/Mesh/UnlitMeshComponent.h`](../../../ToyLib/include/Graphics/Mesh/UnlitMeshComponent.h) | `UnlitMeshComponent` | 個別 |
| [`Graphics/Mesh/WireframeComponent.h`](../../../ToyLib/include/Graphics/Mesh/WireframeComponent.h) | `WireframeComponent` | 直接 |
| [`Graphics/Sprite/FootSpriteComponent.h`](../../../ToyLib/include/Graphics/Sprite/FootSpriteComponent.h) | `FootSpriteComponent` | 直接 |
| [`Graphics/Sprite/GroundConformSpriteComponent.h`](../../../ToyLib/include/Graphics/Sprite/GroundConformSpriteComponent.h) | `GroundConformSpriteComponent` | 直接 |
| [`Graphics/Sprite/NineSliceSpriteComponent.h`](../../../ToyLib/include/Graphics/Sprite/NineSliceSpriteComponent.h) | `NineSliceSpriteComponent` | 直接 |
| [`Graphics/Sprite/SpriteComponent.h`](../../../ToyLib/include/Graphics/Sprite/SpriteComponent.h) | `SpriteComponent` | 直接 |
| [`Graphics/Sprite/TextSpriteComponent.h`](../../../ToyLib/include/Graphics/Sprite/TextSpriteComponent.h) | `TextSpriteComponent` | 直接 |
| [`Graphics/VisualComponent.h`](../../../ToyLib/include/Graphics/VisualComponent.h) | `VisualComponent` | 直接 |

## Input

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`Input/InputPreview.h`](../../../ToyLib/include/Input/InputPreview.h) | `InputPreview` | 個別 |
| [`Input/InputSystem.h`](../../../ToyLib/include/Input/InputSystem.h) | `ButtonState`, `Button`, `InputAction`, `Key`, `PadButton`, `MouseButton`, `ButtonStates`, `MouseState`, `GamepadState`, `InputState`, `InputCapture`, `InputSystem` | 直接 |
| [`Input/Shortcuts.h`](../../../ToyLib/include/Input/Shortcuts.h) | — | 個別 |
| [`Input/ToolShortcuts.h`](../../../ToyLib/include/Input/ToolShortcuts.h) | `Scope`, `Binding` | 個別 |

## Movement

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`Movement/AgentMoveComponent.h`](../../../ToyLib/include/Movement/AgentMoveComponent.h) | `AgentMoveComponent` | 直接 |
| [`Movement/DirMoveComponent.h`](../../../ToyLib/include/Movement/DirMoveComponent.h) | `DirMoveComponent` | 直接 |
| [`Movement/FPSMoveComponent.h`](../../../ToyLib/include/Movement/FPSMoveComponent.h) | `FPSMoveComponent` | 直接 |
| [`Movement/FollowMoveComponent.h`](../../../ToyLib/include/Movement/FollowMoveComponent.h) | `FollowMoveComponent` | 直接 |
| [`Movement/InertiaMoveComponent.h`](../../../ToyLib/include/Movement/InertiaMoveComponent.h) | `InertiaMoveComponent` | 直接 |
| [`Movement/MoveComponent.h`](../../../ToyLib/include/Movement/MoveComponent.h) | `MoveComponent` | 直接 |
| [`Movement/OrbitMoveComponent.h`](../../../ToyLib/include/Movement/OrbitMoveComponent.h) | `OrbitMoveComponent` | 直接 |

## Physics

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`Physics/BoundingVolumeComponent.h`](../../../ToyLib/include/Physics/BoundingVolumeComponent.h) | `OBB`, `BoundingVolumeComponent` | 直接 |
| [`Physics/ColliderComponent.h`](../../../ToyLib/include/Physics/ColliderComponent.h) | `ColliderComponent` | 直接 |
| [`Physics/ColliderFlags.h`](../../../ToyLib/include/Physics/ColliderFlags.h) | `ColliderFlags`, `ColliderFilter` | 個別 |
| [`Physics/ColliderRegistry.h`](../../../ToyLib/include/Physics/ColliderRegistry.h) | `ColliderHandle`, `ColliderRegistry` | 個別 |
| [`Physics/CollisionRules.h`](../../../ToyLib/include/Physics/CollisionRules.h) | `Response`, `CollisionRule`, `CollisionRules` | 個別 |
| [`Physics/GravityComponent.h`](../../../ToyLib/include/Physics/GravityComponent.h) | `GravityComponent` | 直接 |
| [`Physics/Knockback.h`](../../../ToyLib/include/Physics/Knockback.h) | `Knockback` | 個別 |
| [`Physics/LaserColliderComponent.h`](../../../ToyLib/include/Physics/LaserColliderComponent.h) | `LaserColliderComponent` | 直接 |
| [`Physics/PhysWorld.h`](../../../ToyLib/include/Physics/PhysWorld.h) | `PhysWorld` | 直接 |
| [`Physics/PhysicsQueries.h`](../../../ToyLib/include/Physics/PhysicsQueries.h) | `GroundSource`, `GroundHit`, `Ray`, `RaycastHit`, `ViewQueryDesc`, `ViewQueryHit`, `TerrainGrid`, `PhysicsStats`, `TerrainCollision`, `GroundQueries`, `PhysicsQueries` | 個別 |
| [`Physics/SensorComponent.h`](../../../ToyLib/include/Physics/SensorComponent.h) | `SensorComponent` | 直接 |
| [`Physics/SphereQueries.h`](../../../ToyLib/include/Physics/SphereQueries.h) | — | 直接 |

## Render

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`Render/FrameQueue.h`](../../../ToyLib/include/Render/FrameQueue.h) | `FrameBuckets`, `FrameQueue` | 個別 |
| [`Render/GL/GLBindingPoints.h`](../../../ToyLib/include/Render/GL/GLBindingPoints.h) | — | 個別 |
| [`Render/GL/GLRenderTarget.h`](../../../ToyLib/include/Render/GL/GLRenderTarget.h) | `GLRenderTarget` | 個別 |
| [`Render/GL/GLRenderer.h`](../../../ToyLib/include/Render/GL/GLRenderer.h) | `GLRenderer` | 個別 |
| [`Render/GL/GLShader.h`](../../../ToyLib/include/Render/GL/GLShader.h) | `GLShader` | 個別 |
| [`Render/GL/GLShaderTypes.h`](../../../ToyLib/include/Render/GL/GLShaderTypes.h) | `GLSceneUBO`, `GLShadowSceneUBO` | 個別 |
| [`Render/GL/GLTextureGPU.h`](../../../ToyLib/include/Render/GL/GLTextureGPU.h) | `GLTextureGPU` | 個別 |
| [`Render/GL/UniformNamesGL.h`](../../../ToyLib/include/Render/GL/UniformNamesGL.h) | — | 個別 |
| [`Render/GeometryStreamPool.h`](../../../ToyLib/include/Render/GeometryStreamPool.h) | `GeometryStreamPool` | 個別 |
| [`Render/GpuProfile.h`](../../../ToyLib/include/Render/GpuProfile.h) | `GpuProfileMode`, `GpuTiming`, `GpuSample`, `GpuProfile`, `GpuProfiler` | 個別 |
| [`Render/IRenderOverlay.h`](../../../ToyLib/include/Render/IRenderOverlay.h) | `IRenderOverlay` | 個別 |
| [`Render/IRenderTarget.h`](../../../ToyLib/include/Render/IRenderTarget.h) | `IRenderTarget` | 個別 |
| [`Render/IRenderer.h`](../../../ToyLib/include/Render/IRenderer.h) | `ScreenProjectResult`, `IRenderer` | 直接 |
| [`Render/LightingManager.h`](../../../ToyLib/include/Render/LightingManager.h) | `PointLightData`, `SelectedLocalLights`, `SceneLightData`, `DirectionalLight`, `FogInfo`, `LightingManager` | 直接 |
| [`Render/PostEffect.h`](../../../ToyLib/include/Render/PostEffect.h) | `PostEffectType`, `PostEffectStage`, `PostEffectDesc` | 個別 |
| [`Render/RenderBackendState.h`](../../../ToyLib/include/Render/RenderBackendState.h) | `RenderBackendType`, `RenderBackendState` | 個別 |
| [`Render/RenderEnums.h`](../../../ToyLib/include/Render/RenderEnums.h) | `RenderPass`, `PrimitiveTopology`, `BlendMode`, `CullMode`, `FrontFace` | 個別 |
| [`Render/RenderHandles.h`](../../../ToyLib/include/Render/RenderHandles.h) | `PipelineBackend`, `GeometryHandle`, `TextureHandle`, `PipelineHandle`, `MaterialHandle` | 個別 |
| [`Render/RenderItem.h`](../../../ToyLib/include/Render/RenderItem.h) | `RenderItemType`, `RenderItem` | 個別 |
| [`Render/RenderItemPayloads.h`](../../../ToyLib/include/Render/RenderItemPayloads.h) | `SpritePayload`, `OceanPayload`, `MeshPayload`, `SkinnedMeshPayload`, `UnlitQuadPayload`, `ParticlePayload`, `SkyDomePayload`, `OverlayPayload`, `DebugPayload`, `SurfacePayload` | 個別 |
| [`Render/RenderQueue.h`](../../../ToyLib/include/Render/RenderQueue.h) | `RenderQueue` | 個別 |
| [`Render/RenderStats.h`](../../../ToyLib/include/Render/RenderStats.h) | `VKDrawStats`, `DebugInfo`, `RenderStats` | 個別 |
| [`Render/ResolvedMeshMaterial.h`](../../../ToyLib/include/Render/ResolvedMeshMaterial.h) | `ResolvedMeshMaterial` | 個別 |
| [`Render/SceneCaptureRequest.h`](../../../ToyLib/include/Render/SceneCaptureRequest.h) | `SceneCaptureRequest` | 個別 |
| [`Render/UIScaleInfo.h`](../../../ToyLib/include/Render/UIScaleInfo.h) | `UIScaleInfo` | 個別 |
| [`Render/VK/Pipeline/VKComputePipeline.h`](../../../ToyLib/include/Render/VK/Pipeline/VKComputePipeline.h) | `VKComputePipelineDesc`, `VKComputePipeline` | 個別 |
| [`Render/VK/Pipeline/VKPipeline.h`](../../../ToyLib/include/Render/VK/Pipeline/VKPipeline.h) | `VKDescriptorBindingDesc`, `VKDescriptorSetLayoutDesc`, `VKPushConstantDesc`, `VKPipelineDesc`, `VKRenderingFormats`, `VKPipeline` | 個別 |
| [`Render/VK/Pipeline/VKPipelineLibrary.h`](../../../ToyLib/include/Render/VK/Pipeline/VKPipelineLibrary.h) | `VKPipelineLibrary` | 個別 |
| [`Render/VK/Pipeline/VKPipelinePresets.h`](../../../ToyLib/include/Render/VK/Pipeline/VKPipelinePresets.h) | — | 個別 |
| [`Render/VK/VKComputeQueue.h`](../../../ToyLib/include/Render/VK/VKComputeQueue.h) | `VKComputeQueue`, `VKComputeOutput` | 個別 |
| [`Render/VK/VKDeviceContext.h`](../../../ToyLib/include/Render/VK/VKDeviceContext.h) | `VKDeviceContext` | 個別 |
| [`Render/VK/VKDeviceRetirement.h`](../../../ToyLib/include/Render/VK/VKDeviceRetirement.h) | `VKRetiredImage`, `VKRetiredBuffer`, `VKRetiredCompute`, `VKDeviceRetirement` | 個別 |
| [`Render/VK/VKFrameContext.h`](../../../ToyLib/include/Render/VK/VKFrameContext.h) | `VKFrameContext` | 個別 |
| [`Render/VK/VKPostEffectResources.h`](../../../ToyLib/include/Render/VK/VKPostEffectResources.h) | `VKPostEffectResources` | 個別 |
| [`Render/VK/VKPostMidTarget.h`](../../../ToyLib/include/Render/VK/VKPostMidTarget.h) | `VKPostMidTarget` | 個別 |
| [`Render/VK/VKPushConstants.h`](../../../ToyLib/include/Render/VK/VKPushConstants.h) | `VKSpritePC`, `VKOceanPC`, `VKMeshPC`, `VKShadowPC`, `VKUnlitQuadPC`, `VKDebugPC`, `VKSkyPC`, `VKFadePC`, `VKSurfacePC`, `VKPostEffectPC`, `VKParticlePC`, `VKParticleUpdatePC` | 個別 |
| [`Render/VK/VKRenderer.h`](../../../ToyLib/include/Render/VK/VKRenderer.h) | `VKRenderer` | 個別 |
| [`Render/VK/VKRetirementQueue.h`](../../../ToyLib/include/Render/VK/VKRetirementQueue.h) | `VKRetirementQueue` | 個別 |
| [`Render/VK/VKSceneCaptureResources.h`](../../../ToyLib/include/Render/VK/VKSceneCaptureResources.h) | `VKSceneCaptureResources` | 個別 |
| [`Render/VK/VKSceneRenderTarget.h`](../../../ToyLib/include/Render/VK/VKSceneRenderTarget.h) | `VKSceneRenderTarget` | 個別 |
| [`Render/VK/VKShaderTypes.h`](../../../ToyLib/include/Render/VK/VKShaderTypes.h) | `VKParticleGPU`, `VKPointLight`, `VKSceneUBO`, `VKSkyUBO`, `VKOverlayUBO`, `VKShadowSceneUBO` | 個別 |
| [`Render/VK/VKShadowResources.h`](../../../ToyLib/include/Render/VK/VKShadowResources.h) | `VKShadowResources` | 個別 |
| [`Render/VK/VKSwapchain.h`](../../../ToyLib/include/Render/VK/VKSwapchain.h) | `VKImageFences`, `VKSwapchain` | 個別 |
| [`Render/VK/VKTextureGPU.h`](../../../ToyLib/include/Render/VK/VKTextureGPU.h) | `VKTextureGPU` | 個別 |
| [`Render/VK/VKUniformSet.h`](../../../ToyLib/include/Render/VK/VKUniformSet.h) | `VKUniformSet` | 個別 |
| [`Render/VK/VKUploadBatch.h`](../../../ToyLib/include/Render/VK/VKUploadBatch.h) | `VKUploadBatch` | 個別 |
| [`Render/VK/VKUploadQueue.h`](../../../ToyLib/include/Render/VK/VKUploadQueue.h) | `VKUploadQueue` | 個別 |
| [`Render/VK/VKUtil.h`](../../../ToyLib/include/Render/VK/VKUtil.h) | — | 個別 |
| [`Render/VisualLayer.h`](../../../ToyLib/include/Render/VisualLayer.h) | `VisualLayer` | 個別 |

## ToyLib

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`ToyLib.h`](../../../ToyLib/include/ToyLib.h) | — | 統合 |

## UI

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`UI/ChoiceListActor.h`](../../../ToyLib/include/UI/ChoiceListActor.h) | `ChoiceListActor` | 直接 |
| [`UI/ConfirmDialogActor.h`](../../../ToyLib/include/UI/ConfirmDialogActor.h) | `ConfirmDialogActor` | 直接 |
| [`UI/MessageBoxActor.h`](../../../ToyLib/include/UI/MessageBoxActor.h) | `MessageBoxActor` | 直接 |
| [`UI/MessageTextComponent.h`](../../../ToyLib/include/UI/MessageTextComponent.h) | `MessageTextComponent` | 直接 |
| [`UI/UIFrame.h`](../../../ToyLib/include/UI/UIFrame.h) | `UIFrameStyle`, `UIFrame` | 直接 |
| [`UI/UIInput.h`](../../../ToyLib/include/UI/UIInput.h) | `UIRepeat`, `UIInput` | 直接 |
| [`UI/UILayout.h`](../../../ToyLib/include/UI/UILayout.h) | `UIAnchor`, `UIStretch`, `UIRect`, `UILayout` | 直接 |
| [`UI/UIScreen.h`](../../../ToyLib/include/UI/UIScreen.h) | `UITransition`, `UIScreenState`, `UIScreen` | 直接 |
| [`UI/UIStack.h`](../../../ToyLib/include/UI/UIStack.h) | `UIStack` | 直接 |

## Utils

| 宣言元 | 型名の手掛かり | 読み込み |
|---|---|---|
| [`Utils/Easing.h`](../../../ToyLib/include/Utils/Easing.h) | `Ease` | 個別 |
| [`Utils/Frustum.h`](../../../ToyLib/include/Utils/Frustum.h) | `Plane`, `Frustum` | 個別 |
| [`Utils/FrustumUtil.h`](../../../ToyLib/include/Utils/FrustumUtil.h) | — | 個別 |
| [`Utils/IntParameters.h`](../../../ToyLib/include/Utils/IntParameters.h) | `IntParameters` | 個別 |
| [`Utils/JsonHelper.h`](../../../ToyLib/include/Utils/JsonHelper.h) | — | 直接 |
| [`Utils/Log.h`](../../../ToyLib/include/Utils/Log.h) | `LogLevel` | 直接 |
| [`Utils/LuaTokens.h`](../../../ToyLib/include/Utils/LuaTokens.h) | `LuaTokens` | 個別 |
| [`Utils/MathUtil.h`](../../../ToyLib/include/Utils/MathUtil.h) | `Vector2`, `Vector3`, `Matrix3`, `Matrix4`, `Quaternion` | 直接 |
| [`Utils/StringUtil.h`](../../../ToyLib/include/Utils/StringUtil.h) | — | 直接 |
| [`Utils/Tween.h`](../../../ToyLib/include/Utils/Tween.h) | `Tween` | 直接 |
