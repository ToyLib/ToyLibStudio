// 描画の種類ごとに RenderQueue が保持するデータ。RenderItem の種類に対応する配列を参照する。
#pragma once

#include "Utils/MathUtil.h"
#include <cstddef>
#include <cstdint>

namespace toy {

//==============================
// SpritePayload
//==============================
struct SpritePayload
{
    Vector3 tint    { 1.0f, 1.0f, 1.0f };
    float   opacity { 1.0f };

    // テクスチャの描画範囲（UV、左上原点）：uv = quadUV * uvScale + uvOffset
    // 既定はテクスチャ全体。9-slice やアトラスの一部を貼るときに使う
    Vector2 uvOffset { 0.0f, 0.0f };
    Vector2 uvScale  { 1.0f, 1.0f };
};

//==============================
// OceanPayload (7 vec4)
//==============================
struct OceanPayload
{
    Vector3 deepColor { .015f, .12f, .26f };
    float time { 0.f };
    Vector3 shallowColor { .035f, .48f, .52f };
    float waveScale { 1.f };
    Vector2 wind { 1.f, 0.f };
    float waveStrength { .22f };
    float reflection { .75f };
    float glitter { 1.f };
    float fog { 1.f };
    float foamTime {};
    float depthRange {}; // 0 は従来の視線角による色分け
    Vector2 mapOrigin { 0, 0 };
    Vector2 mapExtent { 0, 0 };
    float minHeight {};
    float heightRange {};
    float foamWidth { .5f };
    float foamStrength {};
    Vector3 foamColor { .9f, .98f, 1.f };
    float padding {};
};

struct MeshPayload
{
    bool    toon { false };

    bool    overrideColor { false };
    Vector3 overrideColorValue { 0.0f, 0.0f, 0.0f };
    float groundTileSize { 0.0f }; // 0 は通常のメッシュ UV
    bool groundFog { true };
    float GroundShaderParam() const { return groundFog ? groundTileSize : -groundTileSize; }
};

//==============================
// SkinnedMeshPayload
//  - palette は RenderItem に残す（描画形態）
//==============================
struct SkinnedMeshPayload
{
    float opacity { 1.0f };
    bool    toon { false };

    bool    overrideColor { false };
    Vector3 overrideColorValue { 0.0f, 0.0f, 0.0f };
};

//==============================
// UnlitQuadPayload
//  白・不透明度 1 でテクスチャの RGBA を維持する。
//==============================
struct UnlitQuadPayload
{
    Vector3 tint    { 1.0f, 1.0f, 1.0f };
    float   opacity { 1.0f };
    bool    useFog  { false };
    bool    alphaMask { false };
};

//==============================
// ParticlePayload
//==============================
struct ParticlePayload
{
    Vector3 cameraRight { 1.0f, 0.0f, 0.0f };
    Vector3 cameraUp    { 0.0f, 1.0f, 0.0f };

    Vector3 tint          { Vector3::One };
    float opacity         { 1 };
    float particleLifeMax { 1.0f };
    float particleSize    { 1.0f };
};

//==============================
// SkyDomePayload
//==============================
struct SkyDomePayload
{
    float skyTime        { 0.0f };
    float skyTimeOfDay   { 0.0f };
    int   skyWeatherType { 0 };
    bool space           { false };
    float spaceAngle     { 0 };
    Vector3 spaceParams  { Vector3::Zero }; // density, brightness, nebula

    Vector3 skySunDir        { Vector3::UnitY };
    Vector3 skyMoonDir       { Vector3::NegUnitY };
    Vector3 skyRawSkyColor   { Vector3::Zero };
    Vector3 skyRawCloudColor { Vector3::Zero };
};

//==============================
// OverlayPayload
//==============================
struct OverlayPayload
{
    float   time { 0.0f };

    float   rainAmount { 0.0f };
    float   fogAmount  { 0.0f };
    float   snowAmount { 0.0f };

    Vector2 resolution { 0.0f, 0.0f };

    float   flareIntensity { 0.0f };
    Vector2 sunPos         { 0.0f, 0.0f };
    Vector3 flareColor     { 1.0f, 0.9f, 0.7f };
};

//==============================
// DebugPayload
//==============================
struct DebugPayload
{
    Vector3 tint    { 1.0f, 1.0f, 1.0f };
    float   opacity { 1.0f };
};

//==============================
// SurfacePayload
//==============================
struct SurfacePayload
{
    float   opacity { 1.0f };
    Vector3 tint    { 1.0f, 1.0f, 1.0f };
    bool    flipX   { false };
    bool    flipY   { false };
    int     mode    { 0 };
    float   time    { 0.0f };
    float   scanlineStrength { 0.5f };
};

} // namespace toy
