#version 460

layout(location = 0) in vec3 inPosition;
layout(location = 2) in vec2 inTexCoord;

layout(location = 0) out vec2 vTexCoord;
layout(location = 1) out vec4 vFog;

layout(set = 0, binding = 0, std140) uniform SceneUBO
{
    mat4 viewProj;

    vec4 cameraPos;
    vec4 ambient;
    vec4 dirDir;
    vec4 dirDiffuse;
    vec4 dirSpecular;
    vec4 fogColor;
    vec4 fogParams;

    int  numPointLights;
    int  _plPad0;
    int  _plPad1;
    int  _plPad2;
} uScene;

layout(push_constant) uniform UnlitQuadPC
{
    mat4 world;
    vec4 tintOpacity;
    int fogMode;
    int alphaMask;
} pc;

void main()
{
    vec4 worldPos = pc.world * vec4(inPosition, 1.0);
    gl_Position = uScene.viewProj * worldPos;
    vTexCoord = inTexCoord;
    vFog = vec4(0.0);
    // 霧の有効範囲がある場合だけ距離から合成率を求める。モード 2 では黒へ減衰させる。
    if (pc.fogMode != 0 && uScene.fogParams.y > uScene.fogParams.x)
    {
        float distanceToEye = distance(worldPos.xyz, uScene.cameraPos.xyz);
        float amount = smoothstep(uScene.fogParams.x, uScene.fogParams.y, distanceToEye);
        vFog = vec4(pc.fogMode == 2 ? vec3(0.0) : uScene.fogColor.rgb, amount);
    }
}
