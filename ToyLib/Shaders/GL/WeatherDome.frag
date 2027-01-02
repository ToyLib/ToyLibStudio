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

//======================================================================
// WeatherDome.frag
//
// ・全天を覆うスカイドーム用フラグメントシェーダ
// ・時間帯・天候・太陽方向から、空／雲／太陽／星／月／天の川を表現
//
//  uTimeOfDay   : 0.0〜1.0（夜→昼→夜）
//  uSunDir      : 太陽のワールド方向ベクトル
//
//======================================================================

out vec4 FragColor;
in vec3 vWorldDir;

//-------------------------
// 共通 Uniform
//-------------------------
uniform float uTime;
uniform float uTimeOfDay;      // 0.0〜1.0（夜→昼→夜）
uniform vec3  uSunDir;         // 太陽方向（ワールド空間）
uniform vec3  uMoonDir;        // 月方向

uniform vec4 uGradient;
uniform vec4 uCloud;
uniform vec4 uCoverage;
uniform vec3 uVisibility;

//======================================================================
// ハッシュ / ノイズ（2D）
//======================================================================
float hash12(vec2 p)
{
    vec3 p3 = fract(vec3(p.x, p.y, p.x) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float vnoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);

    float a = hash12(i);
    float b = hash12(i + vec2(1.0, 0.0));
    float c = hash12(i + vec2(0.0, 1.0));
    float d = hash12(i + vec2(1.0, 1.0));

    vec2 u = f * f * (3.0 - 2.0 * f);

    return mix(mix(a, b, u.x),
               mix(c, d, u.x), u.y);
}

// fbm (2D)
float fbm(vec2 p)
{
    float value = 0.0;
    float amp   = 0.5;
    for (int i = 0; i < 5; ++i)
    {
        value += amp * vnoise(p);
        p = mod(p * 2.0, 1024.0);
        amp *= 0.5;
    }
    return value;
}

//======================================================================
// ハッシュ / ノイズ（3D）
//======================================================================
float hash13(vec3 p)
{
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

float vnoise3(vec3 p)
{
    vec3 i = floor(p);
    vec3 f = fract(p);

    float n000 = hash13(i + vec3(0.0, 0.0, 0.0));
    float n100 = hash13(i + vec3(1.0, 0.0, 0.0));
    float n010 = hash13(i + vec3(0.0, 1.0, 0.0));
    float n110 = hash13(i + vec3(1.0, 1.0, 0.0));
    float n001 = hash13(i + vec3(0.0, 0.0, 1.0));
    float n101 = hash13(i + vec3(1.0, 0.0, 1.0));
    float n011 = hash13(i + vec3(0.0, 1.0, 1.0));
    float n111 = hash13(i + vec3(1.0, 1.0, 1.0));

    vec3 u = f * f * (3.0 - 2.0 * f);

    float nx00 = mix(n000, n100, u.x);
    float nx10 = mix(n010, n110, u.x);
    float nx01 = mix(n001, n101, u.x);
    float nx11 = mix(n011, n111, u.x);

    float nxy0 = mix(nx00, nx10, u.y);
    float nxy1 = mix(nx01, nx11, u.y);

    return mix(nxy0, nxy1, u.z);
}

// fbm (3D) — 全天用（継ぎ目のないノイズ）
float fbm3(vec3 p)
{
    float value = 0.0;
    float amp   = 0.5;

    for (int i = 0; i < 5; ++i)
    {
        value += amp * vnoise3(p);
        p *= 2.0;
        amp *= 0.5;
    }
    return value;
}

//======================================================================
// メイン
//======================================================================
uniform int uSpace;
uniform float uSpaceAngle;
uniform vec3 uSpaceParams;
#include "StarField.glsl"

void main()
{
    // 視線方向（スカイドーム上の方向）
    vec3 dir = normalize(vWorldDir);
    if (uSpace != 0)
    {
        FragColor = vec4(spaceSky(dir, uSpaceAngle, uSpaceParams), 1.0);
        return;
    }

    // 上方向ほど 1.0
    float t = clamp(dir.y, 0.0, 1.0);

    //------------------------------------------------------------------
    // 昼夜ブレンド（uTimeOfDay から Day/Night Strength を算出）
    //------------------------------------------------------------------
    float dayStrength =
        smoothstep(0.15, 0.25, uTimeOfDay) *
        (1.0 - smoothstep(0.75, 0.85, uTimeOfDay));
    float nightStrength = 1.0 - dayStrength;

    vec3 p = dir * 7.0;
    p.xz += vec2(uTime * 0.03, uTime * 0.01);
    float density = fbm3(p);
    float cloudAlpha = min(smoothstep(uCoverage.x, uCoverage.y, density) + uCoverage.z, 1.0) * uCoverage.w;
    float flash = step(0.98, fract(sin(uTime * 12.0) * 43758.5453));
    vec3 skyColor = uGradient.xyz * mix(0.6, 1.0, t) + vec3(uGradient.w + flash * uCloud.w);
    vec3 finalColor = mix(skyColor, uCloud.xyz, cloudAlpha * 0.8);
    vec3 celestialLight = vec3(0.0);

    // 星の配置を固定し、二つの分布の輝度だけを変える。
    float celestial = uVisibility.y;
    if (nightStrength > 0.01)
    {
        float strength = nightStrength * smoothstep(0.0, 0.4, t) * (1.0 - cloudAlpha);
        if (uVisibility.z > 0.0)
        {
            finalColor += starField(dir, 0.55) * uVisibility.z * strength;
        }
        if (celestial > 0.0)
        {
            finalColor += starField(dir, 0.38) * celestial * strength;
        }
    }

    if (nightStrength > 0.01 && celestial > 0.0)
    {
        vec3 moonDir = normalize(uMoonDir);

        float m = clamp(dot(dir, -moonDir), 0.0, 1.0);

        float moonDisk = smoothstep(0.985, 1.0, m);
        float moonGlow = pow(m, 7680.0);
        float halo     = pow(m, 60.0);

        vec3 moonColor   = vec3(1.2, 1.15, 1.0);
        float cloudBlock = 1.0 - cloudAlpha;

        float moonIntensity =
            (moonDisk * 1.0 +
             moonGlow * 0.6 +
             halo     * 0.4) *
             nightStrength * cloudBlock;

        celestialLight += moonColor * moonIntensity;
    }

    //==================================================================
    // 天の川 (Milky Way)
    //  - CLEAR のみ
    //==================================================================
    if (nightStrength > 0.01 && celestial > 0.0)
    {
        finalColor += galaxy(dir, uTime * 0.02) * celestial * nightStrength * (1.0 - cloudAlpha) * 0.7;
    }

    //==================================================================
    // 太陽ハイライト（サンディスク＆グロー）
    //  - CLEAR のみ
    //==================================================================
    if (celestial > 0.0)
    {
        float hour = uTimeOfDay * 24.0;

        const float sunriseHour  = 6.0;
        const float sunsetHour   = 18.5;
        const float dawnSpanHour = 1.0;
        const float duskSpanHour = 1.5;

        float sunVisibility = 0.0;

        if (hour >= sunriseHour - dawnSpanHour && hour < sunriseHour + dawnSpanHour)
        {
            float tt = (hour - (sunriseHour - dawnSpanHour)) / (dawnSpanHour * 2.0);
            sunVisibility = clamp(tt, 0.0, 1.0);
        }
        else if (hour >= sunriseHour + dawnSpanHour && hour <= sunsetHour - duskSpanHour)
        {
            sunVisibility = 1.0;
        }
        else if (hour > sunsetHour - duskSpanHour && hour <= sunsetHour + duskSpanHour)
        {
            float tt = (sunsetHour + duskSpanHour - hour) / (duskSpanHour * 2.0);
            sunVisibility = clamp(tt, 0.0, 1.0);
        }

        if (sunVisibility > 0.001)
        {
            float sunAmount = clamp(dot(dir, -normalize(uSunDir)), 0.0, 1.0);

            float sunCore = pow(sunAmount, 4096.0);
            float sunHalo = pow(sunAmount, 100.0);

            vec3 sunCoreColor = vec3(1.3, 1.1, 0.8);
            vec3 sunHaloColor = vec3(1.1, 0.9, 0.7);
            vec3 sunGlow = sunCoreColor * sunCore + sunHaloColor * sunHalo;

            float cloudFactor = 1.0 - cloudAlpha;
            sunGlow *= sunVisibility * cloudFactor;

            celestialLight += sunGlow;
        }
    }

    //------------------------------------------------------------------
    // 最終出力
    //------------------------------------------------------------------
    // 水平線で遠景の霧色に合わせ、視程が短いほど霞を高くする。
    float fogFar = uScene.fogParams.y;
    float height = uVisibility.x
                 * mix(1.3, 1.0, smoothstep(100.0, 400.0, fogFar));
    float haze = 1.0 - smoothstep(0.0, height, t);
    if (fogFar <= uScene.fogParams.x || fogFar >= 1.0e9)
        haze = 0.0;

    finalColor = mix(finalColor, uScene.fogColor.rgb, haze);
    // 太陽と月は霞越しにも光を少し残す。
    finalColor += celestialLight * celestial * (1.0 - 0.8 * haze);
    FragColor = vec4(finalColor, 1.0);
}
