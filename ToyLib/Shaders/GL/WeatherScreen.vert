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

//==================================================
// WeatherScreen.vert
// 前景エフェクト（雨・雪・フォグなど）のフルスクリーン描画用。
// 画面に貼るだけの四角形（-1〜1 の2D頂点）をそのまま出力し、
// UV を [0,1] に変換してフラグメントシェーダに渡す。
//==================================================

//------------------------------
// Attributes
//------------------------------
layout (location = 0) in vec2 aPos;  // フルスクリーン用の頂点(-1〜1の範囲)

//------------------------------
// Varyings
//------------------------------
out vec2 vUV; // [0,1] の UV 座標をフラグメントへ送る

//==================================================
// メイン
//==================================================
void main()
{
    // aPos: [-1, +1] なので、UV にするため 0.5 を掛けてオフセット加算
    //
    //   -1 → 0
    //    0 → 0.5
    //   +1 → 1
    //
    // カメラの移動に影響されないよう、全画面の頂点から直接 UV を求める。
    vUV = aPos * 0.5 + 0.5;

    // フルスクリーン四角形なので World/ViewProj 変換は不要
    gl_Position = vec4(aPos, 0.0, 1.0);
}
