#version 410 core

//======================================================================
// ToyLib Uniform Contract (v2) - SceneUBO
//   C++ mirror : Render/GL/GLShaderTypes.h  (GLSceneUBO)
//   Binding    : Render/GL/GLBindingPoints.h (kSceneUBOBinding = 1)
//======================================================================

struct ObjectData
{
    mat4 world;
};

struct MaterialData
{
    sampler2D baseMap;

    vec3 baseColor;
    bool useTexture;

    bool toon;

    bool overrideEnabled;
    vec3 overrideColor;

    float specPower;
};

// GL 4.1 は layout(binding=N) 不可 → C++ 側で glUniformBlockBinding 設定済み
// row_major: ToyLib は v*M（行ベクトル×行列）規約
layout(std140, row_major) uniform SceneUBO
{
    mat4  viewProj;
    vec4  cameraAndSun;      // xyz=cameraPos, w=sunIntensity
    vec4  ambientLight;      // xyz=ambient
    vec4  dirDirection;      // xyz=dirLight.direction
    vec4  dirDiffuse;        // xyz=dirLight.diffuse
    vec4  dirSpecular;       // xyz=dirLight.specular
    int   numPointLights;
    int   _plPad0, _plPad1, _plPad2;
    vec4  plPosRadius[16];      // xyz=position, w=radius
    vec4  plColorIntensity[16]; // xyz=color, w=intensity
    vec4  plAtten[16];          // x=constant, y=linear, z=quadratic
    vec4  fogColor;            // xyz=fog.color
    vec4  fogParams;           // x=minDist, y=maxDist
    mat4  lightViewProj0;
    mat4  lightViewProj1;
    vec4  shadowParams;        // x=cascadeSplit0, y=cascadeBlend, z=shadowBias
    ivec4 shadowFlags;         // x=shadowEnable
} uScene;

uniform sampler2DShadow uShadowMap0;
uniform sampler2DShadow uShadowMap1;

uniform ObjectData   uObject;
uniform MaterialData uMaterial;

//==============================================================
// RenderSurface.vert
//  - 3D空間に置く “映像面(板ポリ)” 用
//  - RTT/Texture を貼って表示する（ビルボード無し）
//  - ToyLib 規約：vec4 * mat4（右掛け）
//==============================================================

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal; // 現状未使用（将来用）
layout(location = 2) in vec2 aUV;

out vec2 vUV;

// 表示面の位置だけを投影し、UV はメッシュの値を引き継ぐ。
void main()
{
    vUV = aUV;
    gl_Position = vec4(aPos, 1.0) * uObject.world * uScene.viewProj;
}
