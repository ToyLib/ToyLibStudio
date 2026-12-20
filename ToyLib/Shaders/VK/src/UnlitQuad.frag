#version 460

//======================================================================
// UnlitQuad.frag
//  - テクスチャ * tint / alpha
//  - Lighting / Shadow は使わない
//======================================================================

layout(location = 0) in vec2 vTexCoord;
layout(location = 1) in vec4 vFog;
layout(location = 0) out vec4 outColor;

//--------------------------------------------------------------------
// set=1 : BaseMap
//--------------------------------------------------------------------
layout(set = 1, binding = 0) uniform sampler2D uBaseMap;

//--------------------------------------------------------------------
// Push Constants
//--------------------------------------------------------------------
layout(push_constant) uniform UnlitQuadPC
{
    mat4 world;
    vec4 tintAlpha; // xyz=tint, w=alpha
    int fogMode;
    int alphaMask;
} pc;

void main()
{
    vec4 base = texture(uBaseMap, vTexCoord);

    base.rgb *= pc.tintAlpha.rgb;
    base.a   *= pc.tintAlpha.a;
    // 霧は色だけに合成し、テクスチャと描画指定から求めた透明度を保つ。
    if (pc.alphaMask != 0)
    {
        if (base.a < 0.5)
        {
            discard;
        }
        base.a = 1.0;
    }
    base.rgb = mix(base.rgb, vFog.rgb, vFog.a);

    outColor = base;
}
