#version 410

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
    vec4 spotDirectionInner[16]; // xyz=direction, w=innerCos
    mat4 spotVP0;
    mat4 spotVP1;
} uScene;

in vec3 fragWorldPos;
out vec4 outColor;
uniform vec4 deepTime;
uniform vec4 shallowScale;
uniform vec4 windSurface;
uniform vec4 glitterFog;
uniform vec4 mapBounds;
uniform vec4 heightFoam;
uniform vec4 foamColor;
uniform sampler2D terrainMap;

// 複数の進行波の勾配を加算する。画素より細かい波は遠方で弱める。
vec2 wave(vec2 p, vec2 direction, float frequency, float phase, float footprint)
{
    float angle = dot(p, direction) * frequency - phase;
    float filterWeight = 1.0 - smoothstep(0.55, 2.6, frequency * footprint);
    return direction * (cos(angle) + 0.22 * cos(2.0 * angle)) * filterWeight;
}

void main()
{
    vec2 wind = windSurface.xy;
    vec2 across = vec2(-wind.y, wind.x);
    vec2 p = vec2(dot(fragWorldPos.xz, wind), dot(fragWorldPos.xz, across)) * shallowScale.w;
    float footprint = max(length(dFdx(p)), length(dFdy(p)));
    float t = deepTime.w;
    vec2 slope = wave(p, vec2(.96, .28), 1.4, t * 1.45, footprint) * .40
               + wave(p, vec2(.60,-.80), 2.1, t * 1.82, footprint) * .32;
    p += slope * .24;
    slope += wave(p, vec2(.80, .60), 4.6, t * 2.62, footprint) * .33
           + wave(p, vec2(.28,-.96), 7.3, t * 3.30, footprint) * .23;
    p += slope * .085;
    slope += wave(p, vec2(.96,-.28), 13.1, t * 4.43, footprint) * .19
           + wave(p, vec2(.60, .80), 23.7, t * 5.96, footprint) * .14
           + wave(p, vec2(.80,-.60), 41.3, t * 7.87, footprint) * .09;

    vec2 tilt = (wind * slope.x + across * slope.y) * windSurface.z;
    vec3 N = normalize(vec3(-tilt.x, 1.0, -tilt.y));
    vec3 eye = uScene.cameraAndSun.xyz - fragWorldPos;
    float dist = length(eye);
    vec3 V = eye / max(dist, .0001);
    if (V.y < 0.0)
    {
        N = -N;
    }
    vec3 L = -uScene.dirDirection.xyz / max(length(uScene.dirDirection.xyz), .0001);
    vec3 R = reflect(-V, N);
    float facing = clamp(dot(N,V), 0.0, 1.0);
    float fresnel = .06 + .94 * pow(1.0 - facing, 5.0);

    // 空の色は距離霧と環境光から近似する。水色の変化は視線角と波の傾きによる。
    vec3 sun = uScene.dirDiffuse.rgb * smoothstep(-.06, .12, L.y);
    vec3 illumination = uScene.ambientLight.rgb + sun * max(dot(N,L), 0.0);
    vec3 sky = mix(uScene.fogColor.rgb, vec3(.30,.62,.96) * illumination,
                   smoothstep(0.0, .65, R.y));
    float tint = clamp(.12 + .42 * facing + 1.5 * dot(tilt,wind), 0.0, 1.0);
    float foam = 0.0;
    if (mapBounds.z > 0.0 && mapBounds.w > 0.0)
    {
        vec2 pos = fragWorldPos.xz;
        vec2 uv = (pos - mapBounds.xy) / mapBounds.zw;
        vec4 texel = textureLod(terrainMap, uv, 0.0);
        // RG は高さの上位・下位バイト。空白との補間分は B の被覆率で補正。
        float h = dot(texel.rg, vec2(256.0, 1.0)) / (257.0 * max(texel.b, .00001));
        float depth = max(0.0, fragWorldPos.y - (heightFoam.x + h * heightFoam.y));
        bool inside = all(lessThanEqual(abs(uv - .5), vec2(.5)));
        float coverage = inside ? texel.b : 0.0;
        if (glitterFog.w > 0.0)
        {
            tint = coverage * (1.0 - smoothstep(0.0, glitterFog.w, depth));
        }

        if (heightFoam.w > 0.0)
        {
            float d = depth / max(.001, heightFoam.z);
            float aa = min(.3, fwidth(d) * .5);
            // 岸に残る泡と、沖から寄せて途切れる細い波。
            float phase = glitterFog.z * 2.4;
            float ripple = sin(dot(pos, vec2(1.3, .7)) + phase)
                         * cos(dot(pos, vec2(-.8, 2.2)) - phase * .7);
            float front = .38 + .16 * sin(phase + ripple) + .14 * ripple;
            float edge = 1.0 - smoothstep(front - .08 - aa, front + .08 + aa, d);
            float band = abs(d - front - .31 - ripple * .11);
            float lace = (1.0 - smoothstep(.025, .11 + aa, band)) * (.5 + .5 * ripple);
            foam = max(edge, lace) * coverage * heightFoam.w * (1.0 - smoothstep(.85, 1.0, d));
        }
    }
    vec3 water = mix(deepTime.rgb, shallowScale.rgb, tint) * illumination;
    vec3 color = mix(water, sky, fresnel * windSurface.w);
    // うねりの頂点に細い空の映り込みを重ねる。
    float crest = smoothstep(.14, .22, dot(tilt, wind) + .35 * dot(tilt, across));
    color += crest * sky * windSurface.w * .42;
    float highlight = clamp(dot(R,L), 0.0, 1.0);
    color += glitterFog.x * sun * (.23 * pow(highlight, 32.0) + 2.8 * pow(highlight, 460.0));

    color = mix(color, foamColor.rgb * illumination, foam);
    float fog = clamp((dist - uScene.fogParams.x) /
                      max(.0001, uScene.fogParams.y - uScene.fogParams.x), 0.0, 1.0);
    outColor = vec4(mix(color, uScene.fogColor.rgb, fog * glitterFog.y), 1.0);
}
