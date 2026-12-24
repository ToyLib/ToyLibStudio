#version 460

layout(location = 0) out vec4 outColor;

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

layout(push_constant) uniform DebugPC
{
    mat4 world;
    vec4 tintOpacity;
    vec4 params; // x=useLight
} pc;

// useLight が有効な場合だけ環境光を掛ける。透明度は指定値を維持する。
void main()
{
    vec3 col = pc.tintOpacity.rgb;

    if (pc.params.x > 0.5)
    {
        col *= uScene.ambient.rgb;
    }

    outColor = vec4(col, pc.tintOpacity.a);
}
