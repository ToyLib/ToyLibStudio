#version 460

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform FadePC
{
    vec4 colorOpacity; // rgb = color, a = alpha
} pc;

// 画面全体を同じ色で覆う。フェードの進み具合は描画側がアルファ値で指定する。
void main()
{
    outColor = vec4(pc.colorOpacity.rgb, pc.colorOpacity.a);
}
