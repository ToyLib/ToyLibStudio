#pragma once
//
// ToyLib.h
//  - ゲーム側から ToyLib を利用するための統合ヘッダー
//  - Actor やコンポーネント、描画、物理、UI など、ゲーム側で使う公開 API をまとめて参照できる。
//
//  ToyLib 内部では依存関係が分かるよう、使用する型のヘッダーを個別に読み込む。
//

//======================================
// Engine Core
//======================================
#include "Engine/Core/Application.h"
#include "Engine/Core/ApplicationEntry.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/ActorManager.h"
#include "Engine/Core/Component.h"

//======================================
// Input, animation, time and single-instance support
//======================================
#include "Input/InputSystem.h"
#include "Animation/AnimationPlayer.h"
#include "Environment/TimeOfDaySystem.h"
#include "Engine/Runtime/SingleInstance.h"

//======================================
// Engine Render
//======================================
#include "Render/IRenderer.h"
#include "Render/LightingManager.h"

//======================================
// Asset
//======================================

// Asset Manager
#include "Asset/AssetManager.h"

// --- Animation Assets ---
#include "Asset/Animation/AnimationClip.h"

// --- Audio Assets ---
#include "Asset/Audio/Music.h"
#include "Asset/Audio/SoundEffect.h"

// --- Font Assets ---
#include "Asset/Font/TextFont.h"

// --- Geometry Assets ---
#include "Asset/Geometry/Bone.h"
#include "Asset/Geometry/Mesh.h"
#include "Asset/Geometry/VertexArray.h"
#include "Asset/Geometry/Polygon.h"
#include "Asset/Geometry/PrimitiveGeometry.h"
#include "Asset/Geometry/PrimitiveMesh.h"

// --- Material Assets ---
#include "Asset/Material/Material.h"
#include "Asset/Material/Texture.h"

//======================================
// Camera
//======================================
#include "Camera/CameraComponent.h"
#include "Camera/CameraFloorComponent.h"
#include "Camera/FollowCameraComponent.h"
#include "Camera/OrbitCameraComponent.h"
#include "Camera/FixedCameraComponent.h"
#include "Camera/CameraManager.h"
#include "Camera/CameraTransition.h"

//======================================
// Graphics (Visual Components)
//======================================

// 基底コンポーネント
#include "Graphics/VisualComponent.h"

// --- Mesh 系 ---
#include "Graphics/Mesh/MeshComponent.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "Graphics/Mesh/WireframeComponent.h"

// --- Sprite / Billboard 系 ---
#include "Graphics/Sprite/SpriteComponent.h"
#include "Graphics/Billboard/BillboardComponent.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "Graphics/Sprite/NineSliceSpriteComponent.h"
#include "Graphics/Billboard/TextBillboardComponent.h"
#include "Graphics/Sprite/FootSpriteComponent.h"
#include "Graphics/Sprite/GroundConformSpriteComponent.h"


// --- Effect 系 ---
#include "Graphics/Effect/ParticleComponent.h"
#include "Graphics/Effect/PulseComponent.h"
#include "Graphics/Effect/RenderSurfaceComponent.h"
#include "Graphics/Effect/SceneCaptureComponent.h"

// --- Light 系 --
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Light/SpotLightComponent.h"

//======================================
// Environment (Sky, Weather)
//======================================
#include "Environment/OceanHeightMap.h"
#include "Environment/OceanComponent.h"
#include "Environment/GroundPlaneComponent.h"
#include "Environment/SkyDomeComponent.h"
#include "Environment/SpaceDomeComponent.h"
#include "Environment/SkyDomeMeshGenerator.h"
#include "Environment/EnvironmentSystem.h"

//======================================
// Movement
//======================================
#include "Movement/MoveComponent.h"
#include "Movement/AgentMoveComponent.h"
#include "Movement/DirMoveComponent.h"
#include "Movement/FollowMoveComponent.h"
#include "Movement/FPSMoveComponent.h"
#include "Movement/InertiaMoveComponent.h"
#include "Movement/OrbitMoveComponent.h"

//======================================
// Physics
//======================================
#include "Physics/BoundingVolumeComponent.h"
#include "Physics/ColliderComponent.h"
#include "Physics/GravityComponent.h"
#include "Physics/LaserColliderComponent.h"
#include "Physics/PhysWorld.h"
#include "Physics/SensorComponent.h"
#include "Physics/SphereQueries.h"

//======================================
// Audio (再生系)
//======================================
#include "Audio/SoundComponent.h"
#include "Audio/AudioSystem.h"

//======================================
// UI
//======================================
#include "UI/UILayout.h"
#include "UI/UIInput.h"
#include "UI/UIScreen.h"
#include "UI/UIFrame.h"
#include "UI/UIStack.h"
#include "UI/MessageBoxActor.h"
#include "UI/ChoiceListActor.h"
#include "UI/ConfirmDialogActor.h"
#include "UI/MessageTextComponent.h"

//======================================
// Utils
//======================================
#include "Utils/Log.h"
#include "Utils/MathUtil.h"
#include "Utils/Tween.h"
#include "Utils/JsonHelper.h"
#include "Utils/StringUtil.h"


// Debug
#include "Engine/Developer/DebugDraw.h"
#include "Engine/Developer/DebugDrawSystem.h"
#include "Engine/Developer/DebugDrawActor.h"
#include "Engine/Developer/DebugDrawComponent.h"
