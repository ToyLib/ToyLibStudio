#version 460

layout(location = 0) in vec2 vUV;
layout(location = 1) in float vAlpha;

layout(location = 0) out vec4 outColor;

//============================================================
// Particle texture
// set=1, binding=0
//============================================================
layout(set = 1, binding = 0) uniform sampler2D uBaseMap;

layout(location = 2) in vec4 vTintOpacity;
// 粒子のテクスチャに、頂点側で計算した寿命に応じた透明度を反映する。
void main()
{
    if (vAlpha <= 0.0)
    {
        discard;
    }

    vec4 tex = texture(uBaseMap, vUV) * vTintOpacity;

    // 完全透明だけ落とす
    if (tex.a <= 0.001)
    {
        discard;
    }

    float alpha = tex.a * vAlpha;
    if (alpha <= 0.001)
    {
        discard;
    }

    outColor = vec4(tex.rgb, alpha);
}
