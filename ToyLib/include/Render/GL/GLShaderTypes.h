#pragma once

//======================================================================
//  GLShaderTypes.h
//  ・GL シェーダーと共有する CPU 側データ構造
//  ・std140 レイアウト厳守（vec3 は vec4 に拡張、行列は row_major）
//
//  SceneUBO バインディング : kSceneUBOBinding (= 1)
//======================================================================

#include "Render/LightingManager.h"
#include <cstddef>
#include <cstdint>

namespace toy
{

//----------------------------------------------------------------------
//  GLSceneUBO
//  ・GLSL の SceneUBO ブロックと完全に一致させること
//  ・std140: vec4/mat4 は 16B アライン、float は 4B、int は 4B
//  ・row_major: ToyLib の v*M 規約に合わせた行優先行列
//
//  オフセット一覧
//    [  0] viewProj            mat4  64B
//    [ 64] cameraAndSun        vec4  16B  xyz=cameraPos, w=sunIntensity
//    [ 80] ambientLight        vec4  16B  xyz=ambient
//    [ 96] dirDirection        vec4  16B  xyz=dirLight.direction
//    [112] dirDiffuse          vec4  16B  xyz=dirLight.diffuse
//    [128] dirSpecular         vec4  16B  xyz=dirLight.specular
//    [144] numPointLights      int    4B
//    [148] _plPad              int[3] 12B  (padding)
//    [160] plPosRadius         vec4[16] 256B  xyz=pos, w=radius
//    [416] plColorIntensity    vec4[16] 256B  xyz=color, w=intensity
//    [672] plAtten             vec4[16] 256B  x=const, y=linear, z=quad
//    [928] fogColor            vec4  16B  xyz=fog.color
//    [944] fogParams           vec4  16B  x=minDist, y=maxDist
//    [960] lightViewProj0      mat4  64B
//    [1024] lightViewProj1      mat4  64B
//    [1088] shadowParams        vec4  16B  x=cascadeSplit0, y=cascadeBlend, z=bias, w=strength
//    [1104] shadowFlags         ivec4 16B  x=shadowEnable
//    [1120] spotDirectionInner vec4[16] 256B
//    [1376] spotVP0, spotVP1 128B
//  Total: 1504B
//----------------------------------------------------------------------
// GLSL の std140 配置に合わせたシーン定数。メンバーを変更するときはシェーダー側のオフセットも揃える。
struct GLSceneUBO
{
    float viewProj[16];              // offset   0  (64B)

    float cameraAndSun[4];           // offset  64  (16B) xyz=cameraPos, w=sunIntensity
    float ambientLight[4];           // offset  80  (16B) xyz=ambient, w=unused

    float dirDirection[4];           // offset  96  (16B) xyz=direction, w=unused
    float dirDiffuse[4];             // offset 112  (16B) xyz=diffuse,   w=unused
    float dirSpecular[4];            // offset 128  (16B) xyz=specular,  w=unused

    int   numPointLights;            // offset 144  ( 4B)
    int   _plPad[3];                 // offset 148  (12B) padding

    float plPosRadius[kMaxScenePointLights][4];         // offset 160  (256B) xyz=pos, w=radius
    float plColorIntensity[kMaxScenePointLights][4];    // offset 416  (256B) xyz=color, w=intensity
    float plAtten[kMaxScenePointLights][4];             // offset 672  (256B) x=const, y=linear, z=quad

    float fogColor[4];               // offset 928  (16B) xyz=fog.color, w=unused
    float fogParams[4];              // offset 944  (16B) x=minDist, y=maxDist

    float lightViewProj0[16];        // offset 960  (64B)
    float lightViewProj1[16];        // offset 1024  (64B)

    float shadowParams[4];           // offset 1088  (16B) x=cascadeSplit0, y=cascadeBlend, z=bias, w=strength
    int   shadowFlags[4];            // offset 1104  (16B) x=shadowEnable
    float spotDirectionInner[kMaxScenePointLights][4];  // offset 1120, xyz=direction, w=innerCos
    float spotVP0[16];
    float spotVP1[16];
};                                   // total       1504B

static_assert(sizeof(GLSceneUBO) == 1504, "GLSceneUBO size mismatch — check std140 layout");

static_assert(offsetof(GLSceneUBO, viewProj)         ==   0);
static_assert(offsetof(GLSceneUBO, cameraAndSun)     ==  64);
static_assert(offsetof(GLSceneUBO, ambientLight)     ==  80);
static_assert(offsetof(GLSceneUBO, dirDirection)     ==  96);
static_assert(offsetof(GLSceneUBO, dirDiffuse)       == 112);
static_assert(offsetof(GLSceneUBO, dirSpecular)      == 128);
static_assert(offsetof(GLSceneUBO, numPointLights)   == 144);
static_assert(offsetof(GLSceneUBO, _plPad)           == 148);
static_assert(offsetof(GLSceneUBO, plPosRadius)      == 160);
static_assert(offsetof(GLSceneUBO, plColorIntensity) == 416);
static_assert(offsetof(GLSceneUBO, plAtten)          == 672);
static_assert(offsetof(GLSceneUBO, fogColor)         == 928);
static_assert(offsetof(GLSceneUBO, fogParams)        == 944);
static_assert(offsetof(GLSceneUBO, lightViewProj0)   == 960);
static_assert(offsetof(GLSceneUBO, lightViewProj1)   == 1024);
static_assert(offsetof(GLSceneUBO, shadowParams)     == 1088);
static_assert(offsetof(GLSceneUBO, shadowFlags)      == 1104);
static_assert(offsetof(GLSceneUBO, spotDirectionInner) == 1120);

//----------------------------------------------------------------------
//  GLShadowSceneUBO
//  ・シャドウ深度パス専用（VK の ShadowSceneUBO に相当）
//  ・binding = kShadowUBOBinding (= 2)
//----------------------------------------------------------------------
struct GLShadowSceneUBO
{
    float lightVP[16];               // offset   0  (64B)
};

static_assert(sizeof(GLShadowSceneUBO) == 64, "GLShadowSceneUBO size mismatch — check std140 layout");

} // namespace toy
