#version 460
layout(set=0, binding=0, std140, row_major) uniform SceneUBO { mat4 viewProj; };
layout(push_constant) uniform PointParams { vec4 uPointParams; };
layout(location=0) in vec4 positionSize;
layout(location=1) in vec4 colorOpacity;
layout(location=0) out vec2 uv;
layout(location=1) out vec4 tint;

void main()
{
    const vec2 corners[6] = vec2[6](vec2(-1,-1), vec2(1,-1), vec2(-1,1),
                                    vec2(-1,1), vec2(1,-1), vec2(1,1));
    uv = corners[gl_VertexIndex];
    vec4 clip = vec4(positionSize.xyz, 1.0) * viewProj;
    // 透視除算で大きさが変わらないよう、画面上のオフセットに clip.w を掛けてから加える。
    clip.xy += uv * max(positionSize.w, 0.0) * uPointParams.xy * clip.w;
    gl_Position = clip;
    tint = vec4(colorOpacity.rgb, clamp(colorOpacity.a, 0.0, 1.0) * uPointParams.z);
}
