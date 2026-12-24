#version 460

layout(location=0) in vec2 vUV;

layout(location=0) out vec4 outColor;

layout(set=1, binding=0) uniform sampler2D uBaseMap;

layout(push_constant) uniform PC
{
    layout(offset = 64) vec4 tintOpacity; // VS の mat4(64) の後ろ
} pc;

// テクスチャの色と透明度にスプライトごとの色と透明度を掛け合わせる。
void main()
{
    vec4 tex = texture(uBaseMap, vUV);
    outColor = tex * pc.tintOpacity;
}
