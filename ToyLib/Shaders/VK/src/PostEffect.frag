#version 460

layout(location = 0) in vec2 vTex;
layout(location = 0) out vec4 outColor;

//======================================================================
// Textures
//  set=0, binding=0 : scene color
//======================================================================
layout(set = 0, binding = 0) uniform sampler2D uSceneTex;

//======================================================================
// Push Constants
//  x = postType
//  y = intensity
//  z = time
//  w = flipY
//======================================================================
layout(push_constant) uniform PostPC
{
    vec4 params0; // x=postType, y=intensity, z=time, w=flipY
} pc;

// ------------------------------------------------------------
// utilities
// ------------------------------------------------------------
float hash12(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

vec3 applySepia(vec3 c)
{
    vec3 s;
    s.r = dot(c, vec3(0.393, 0.769, 0.189));
    s.g = dot(c, vec3(0.349, 0.686, 0.168));
    s.b = dot(c, vec3(0.272, 0.534, 0.131));
    return clamp(s, 0.0, 1.0);
}

vec3 applyGrayscale(vec3 c)
{
    float g = dot(c, vec3(0.299, 0.587, 0.114));
    return vec3(g);
}

vec2 barrelDistort(vec2 uv, float k)
{
    vec2 p = uv * 2.0 - 1.0;
    float r2 = dot(p, p);
    p *= (1.0 + k * r2);
    return p * 0.5 + 0.5;
}

vec3 adjustSaturation(vec3 c, float s)
{
    float l = dot(c, vec3(0.299, 0.587, 0.114));
    return mix(vec3(l), c, s);
}

float softVignette(vec2 uv)
{
    // center=1, edge=0 (smooth)
    vec2 p = uv * 2.0 - 1.0;
    float r = length(p);
    return smoothstep(1.0, 0.25, r);
}

vec2 dreamyWarp(vec2 uv, float t, float strength)
{
    float w = sin(t * 0.003 + uv.y * 0.06);
    vec2 dir = vec2(0.45, 1.0);
    uv += dir * w * (0.0042 * strength);
    return uv;
}

float paperNoise(vec2 uv, float t)
{
    float n1 = hash12(uv * vec2(900.0, 700.0) + t * 0.3);
    float n2 = hash12(uv * vec2(240.0, 180.0) - t * 0.2);
    return 0.6 * n1 + 0.4 * n2;
}

// FairyLand sparkle: 4-point star
//   uv: 非反転 UV, aspect: width/height
vec3 fairySparkle(vec2 uv, float t, float sky, float I, float aspect)
{
    vec3  col = vec3(0.0);
    vec2  a   = vec2(uv.x * aspect, uv.y);       // 正方形セル用の座標

    // --- 4-point star ---
    {
        float grid = 48.0;
        vec2  cell = floor(a * grid);
        vec2  f    = fract(a * grid) - 0.5;
        float rnd  = hash12(cell);
        if (rnd > 0.92)
        {
            vec2  ofs = (vec2(hash12(cell + 7.1), hash12(cell + 3.7)) - 0.5) * 0.4;
            float ang = (hash12(cell + 1.3) - 0.5) * 0.9;
            float s   = mix(0.6, 1.3, hash12(cell + 5.9));      // サイズのばらつき
            mat2  rot = mat2(cos(ang), -sin(ang), sin(ang), cos(ang));
            vec2  q   = rot * (f - ofs) / s;

            float core = exp(-dot(q, q) * 400.0);
            float rayH = exp(-abs(q.y) * 120.0) * exp(-abs(q.x) * 9.0);
            float rayV = exp(-abs(q.x) * 120.0) * exp(-abs(q.y) * 9.0);
            float star = core + 0.6 * (rayH + rayV);

            float tw = 0.5 + 0.5 * sin(t * (1.5 + 3.5 * rnd) + rnd * 6.2831);
            col += star * tw * tw * vec3(1.0, 0.95, 0.85) * (0.9 * I * mix(0.25, 1.0, sky));
        }
    }

    return col;
}

vec2 ApplyFlip(vec2 inUV, int flipY)
{
    vec2 outUV = inUV;
    if (flipY != 0)
    {
        outUV.y = 1.0 - outUV.y;
    }
    return outUV;
}

void main()
{
    // fxUV : 画面効果計算用（上下反転しない）
    // uv   : テクスチャ参照用（必要なら上下反転する）
    vec2 fxUV = vTex;

    // 浮動小数点で渡された効果の種類と反転フラグを整数に戻す。
    int   uPostType    = int(pc.params0.x + 0.5);
    float uIntensity   = pc.params0.y;
    float uTime        = pc.params0.z;
    int   uFlipY       = int(pc.params0.w + 0.5);

    vec2 uv = ApplyFlip(fxUV, uFlipY);

    // ------------------------------------------------------------
    // None
    // ------------------------------------------------------------
    if (uPostType == 0)
    {
        outColor = texture(uSceneTex, uv);
        return;
    }

    float I = clamp(uIntensity, 0.0, 1.0);

    // ------------------------------------------------------------
    // Sepia
    // ------------------------------------------------------------
    if (uPostType == 1)
    {
        vec3 c = texture(uSceneTex, uv).rgb;
        vec3 sep = applySepia(c);
        sep = mix(sep, pow(sep, vec3(0.9)), 0.25);

        vec3 outRgb = mix(c, sep, I);
        outColor = vec4(outRgb, 1.0);
        return;
    }

    // ------------------------------------------------------------
    // CRT
    // ------------------------------------------------------------
    if (uPostType == 2)
    {
        // 効果計算は非反転 UV で行う
        vec2 warpedFX = barrelDistort(fxUV, 0.10 * I);

        // 範囲外は縁のピクセルに丸める（黒で打ち切らない）。
        // 四隅の見た目は下の rounded corners マスクだけに任せることで、
        // 低intensity時にここでうっすら四角く切れて見える問題を防ぐ。
        warpedFX = clamp(warpedFX, 0.0, 1.0);

        // サンプル用 UV のみ flip を適用
        vec2 warped = ApplyFlip(warpedFX, uFlipY);

        float jitter = (hash12(vec2(floor(warpedFX.y * 240.0), uTime)) - 0.5) * 0.0025 * I;
        warped.x += jitter;

        float ca = 0.0015 * I;
        vec3 c;
        c.r = texture(uSceneTex, warped + vec2( ca, 0.0)).r;
        c.g = texture(uSceneTex, warped).g;
        c.b = texture(uSceneTex, warped + vec2(-ca, 0.0)).b;

        float scan = 0.85 + 0.15 * sin((warpedFX.y * 2.0 - 1.0) * 800.0);
        c *= mix(1.0, scan, 0.8 * I);

        float mask = 0.90 + 0.10 * sin(warpedFX.x * 1200.0);
        c *= mix(1.0, mask, 0.6 * I);

        float n = hash12(warpedFX * vec2(640.0, 360.0) + uTime * 10.0);
        c += (n - 0.5) * 0.06 * I;

        c = clamp(c, 0.0, 1.0);
        c = mix(c, pow(c, vec3(1.05)), 0.35 * I);

        // rounded corners（四隅を丸める。アスペクト比補正して真円に近い丸みにする）
        //    辺の中央は明るさを保ち、丸めた四隅だけを暗くする。
        //    ここより前で加算されるgrainノイズなどが黒い縁の外にはみ出て
        //    「色が流れて見える」ことがないよう、最後に一番最後に掛ける。
        vec2 crtRes    = vec2(textureSize(uSceneTex, 0));
        float crtAspect = crtRes.x / max(crtRes.y, 1.0);
        // 上下左右にも黒縁がちゃんと出るよう、四隅だけでなく全辺を内側に寄せる
        vec2 cornerHalf = vec2(0.5 * crtAspect, 0.5) - 0.05;
        float cornerRad = 0.09;
        vec2 cp = (warpedFX - 0.5) * vec2(crtAspect, 1.0);
        vec2 cq = abs(cp) - cornerHalf + vec2(cornerRad);
        float cornerDist = length(max(cq, 0.0)) + min(max(cq.x, cq.y), 0.0) - cornerRad;
        // 縁の手前からなだらかにフェードさせる（0.01幅だと硬い黒縁になって濃く見えるため）
        float cornerMask = 1.0 - smoothstep(-0.03, 0.02, cornerDist);
        c *= mix(1.0, cornerMask, I);

        outColor = vec4(c, 1.0);
        return;
    }

    // ------------------------------------------------------------
    // FairyLand (B): strong pastel + glow + split tone + sky-fog + sparkle
    //   I=0.3 前後で従来(A)程度、I=1.0 でかなり極端
    // ------------------------------------------------------------
    if (uPostType == 3)
    {
        // 効果の意味付けは非反転 UV 基準
        vec2 uv2 = fxUV;

        // 1) sky factor (top weighted)
        float sky = smoothstep(0.20, 0.90, uv2.y);
        sky = pow(sky, 1.2);

        // 2) dreamy warp (stronger, still weaker on ground)
        float warpStrength = I * mix(0.8, 3.0, sky);
        uv2 = dreamyWarp(uv2, uTime, warpStrength);

        // サンプル時だけ flip
        vec3 base = texture(uSceneTex, ApplyFlip(uv2, uFlipY)).rgb;

        // 3) soft glow: 2 rings x 8 taps, bright part only
        vec3 glow = vec3(0.0);
        float rad = 0.006 * I;
        for (int i = 0; i < 8; ++i)
        {
            float a = float(i) * 0.785398;
            vec2  d = vec2(cos(a), sin(a));
            glow += texture(uSceneTex, ApplyFlip(uv2 + d * rad, uFlipY)).rgb;
            glow += texture(uSceneTex, ApplyFlip(uv2 + d * rad * 2.5, uFlipY)).rgb;
        }
        glow /= 16.0;
        vec3 bright = max(glow - 0.45, 0.0) / 0.55;
        vec3 c = mix(base, glow, 0.35 * I);          // 全体を少しソフトフォーカス
        c += bright * vec3(1.0, 0.85, 0.95) * (0.9 * I);

        // 4) pastel lift + saturation
        c = pow(c, vec3(mix(1.0, 0.72, I)));
        c = adjustSaturation(c, mix(1.0, 1.45, I));
        c = mix(c, vec3(1.0, 0.96, 1.0), 0.12 * I);   // 黒を浮かせてパステルに

        // 5) split tone: shadows=mint/blue, highlights=pink/peach
        float l = dot(c, vec3(0.299, 0.587, 0.114));
        vec3 shadowTint    = vec3(0.70, 0.95, 1.00);
        vec3 highlightTint = vec3(1.00, 0.82, 0.92);
        vec3 tone = mix(shadowTint, highlightTint, smoothstep(0.2, 0.8, l));
        c = mix(c, c * tone * 1.15, 0.6 * I);

        // 6) sky fog
        vec3 fogTint = vec3(0.92, 0.82, 0.98);
        float fogAmt = (0.12 + 0.55 * sky) * I;
        c = mix(c, fogTint, fogAmt);

        // 7) edge glow (lavender haze instead of darkening)
        vec2 p = uv2 * 2.0 - 1.0;
        float edge = smoothstep(0.35, 1.6, dot(p, p));
        c = mix(c, vec3(0.95, 0.85, 1.0), edge * 0.55 * I);

        // 8) sparkle (4-point star)
        vec2  ts     = vec2(textureSize(uSceneTex, 0));
        float aspect = ts.x / max(ts.y, 1.0);
        c += fairySparkle(uv2, uTime, sky, I, aspect);

        outColor = vec4(clamp(c, 0.0, 1.0), 1.0);
        return;
    }

    // ------------------------------------------------------------
    // Noisy: pure procedural noise overlay, strength = uIntensity
    // ------------------------------------------------------------
    if (uPostType == 4)
    {
        vec3 c = texture(uSceneTex, uv).rgb;

        float p = paperNoise(fxUV, uTime);

        float grainStrength = 0.8 * I;
        c *= mix(1.0, p + 0.15, grainStrength);

        float n = hash12(fxUV * vec2(700.0, 500.0) + uTime * 0.2) - 0.5;
        c += n * (0.14 * I);

        outColor = vec4(clamp(c, 0.0, 1.0), 1.0);
        return;
    }

    // ------------------------------------------------------------
    // Grayscale
    // ------------------------------------------------------------
    if (uPostType == 5)
    {
        vec3 c = texture(uSceneTex, uv).rgb;
        vec3 g = applyGrayscale(c);

        vec3 outRgb = mix(c, g, I);
        outColor = vec4(outRgb, 1.0);
        return;
    }
    
    // ------------------------------------------------------------
    // Monochrome
    // ------------------------------------------------------------
    if (uPostType == 6)
    {
        vec3 c = texture(uSceneTex, uv).rgb;

        // 通常グレースケール
        float g = dot(c, vec3(0.299, 0.587, 0.114));
        vec3 gray = vec3(g);

        // 輝度 0.5 を境に白と黒に分ける。
        float threshold = 0.5;
        vec3 bw = vec3(step(threshold, g));

        // I に応じて段階的に遷移
        // 0.0 → 元画像
        // 0.5 → グレースケール
        // 1.0 → 完全白黒
        vec3 mid = mix(c, gray, clamp(I * 2.0, 0.0, 1.0));
        vec3 outRgb = mix(mid, bw, clamp((I - 0.5) * 2.0, 0.0, 1.0));

        outColor = vec4(outRgb, 1.0);
        return;
    }

    // ------------------------------------------------------------
    // Watercolor: edge-pooled pigment + wet-on-wet bleed + flat washes
    //   (no paper texture input — everything is derived from uSceneTex)
    // ------------------------------------------------------------
    if (uPostType == 7)
    {
        // I=0 でエフェクト完全オフになるよう、内部は常に「フル強度」で計算し
        // 最後に元画像と I でクロスフェードする(内部係数を I で個別に薄めない)
        vec3 orig = texture(uSceneTex, uv).rgb;

        vec2 texel = 1.0 / vec2(textureSize(uSceneTex, 0));

        // --- wet-on-wet bleed: warp the sample UV with slow low-freq noise ---
        float wn1 = hash12(fxUV * 5.0 + uTime * 0.05) - 0.5;
        float wn2 = hash12(fxUV * 11.0 - uTime * 0.07) - 0.5;
        vec2 warpUV = uv + vec2(wn1, wn2) * (4.0 * texel);

        // --- soft multi-tap sample: emulate pigment diffusion in wet paper ---
        vec3 c  = texture(uSceneTex, warpUV).rgb * 0.4;
        c += texture(uSceneTex, warpUV + vec2( texel.x,  texel.y) * 1.5).rgb * 0.15;
        c += texture(uSceneTex, warpUV + vec2(-texel.x,  texel.y) * 1.5).rgb * 0.15;
        c += texture(uSceneTex, warpUV + vec2( texel.x, -texel.y) * 1.5).rgb * 0.15;
        c += texture(uSceneTex, warpUV + vec2(-texel.x, -texel.y) * 1.5).rgb * 0.15;

        // --- edge detect on the un-warped scene: pigment pools at boundaries ---
        float lL = dot(texture(uSceneTex, uv - vec2(texel.x, 0.0)).rgb, vec3(0.299, 0.587, 0.114));
        float lR = dot(texture(uSceneTex, uv + vec2(texel.x, 0.0)).rgb, vec3(0.299, 0.587, 0.114));
        float lU = dot(texture(uSceneTex, uv - vec2(0.0, texel.y)).rgb, vec3(0.299, 0.587, 0.114));
        float lD = dot(texture(uSceneTex, uv + vec2(0.0, texel.y)).rgb, vec3(0.299, 0.587, 0.114));
        float edge = smoothstep(0.03, 0.30, abs(lL - lR) + abs(lU - lD));

        c *= mix(1.0, 0.55, edge);

        // --- gentle color shaping ---
        c = adjustSaturation(c, 0.90);
        c = pow(c, vec3(0.92));
        c = clamp(c, 0.0, 1.0);

        // --- posterize into flat pigment washes ---
        c = floor(c * 12.0 + 0.5) / 12.0;

        // --- procedural granulation (pigment settling, no paper photo needed) ---
        float grain = paperNoise(fxUV, uTime);
        c *= (0.90 + 0.20 * grain);

        // --- fine dry-brush speckle ---
        float speck = hash12(fxUV * vec2(760.0, 620.0) + uTime * 0.15) - 0.5;
        c += speck * 0.02;

        c = clamp(c, 0.0, 1.0);

        outColor = vec4(mix(orig, c, I), 1.0);
        return;
    }

    // ------------------------------------------------------------
    // OldFilm: sepia tint + flicker + vertical scratch + grain + vignette
    // ------------------------------------------------------------
    if (uPostType == 8)
    {
        vec3 orig = texture(uSceneTex, uv).rgb;

        // 低フレームレート風に時間を量子化(スクラッチ/グレインが「コマ落ち」する)
        float frame = floor(uTime * 12.0);

        vec3 c = orig;

        // --- aged sepia tint ---
        c = mix(c, applySepia(c), 0.6);
        c = adjustSaturation(c, 0.7);

        // --- global brightness flicker ---
        float flicker = 0.90 + 0.10 * hash12(vec2(frame, 3.7));
        c *= flicker;

        // --- vertical scratch: a thin line that jumps every "frame" ---
        float scratchX = hash12(vec2(frame, 11.0));
        float scratchDist = abs(fxUV.x - scratchX);
        float scratchOn = step(0.85, hash12(vec2(frame, 22.0)));
        c *= mix(1.0, 0.1, smoothstep(0.0006, 0.0, scratchDist) * scratchOn);

        // --- film grain (re-seeded per frame) ---
        float grain = hash12(fxUV * vec2(800.0, 600.0) + frame * 13.0) - 0.5;
        c += grain * 0.12;

        // --- vignette ---
        c *= mix(0.55, 1.0, softVignette(fxUV));

        // --- slight contrast lift ---
        c = clamp(c, 0.0, 1.0);
        c = mix(c, pow(c, vec3(1.15)), 0.4);

        outColor = vec4(mix(orig, clamp(c, 0.0, 1.0), I), 1.0);
        return;
    }

    // LDR bloom. Sample two radii and retain the source color of bright areas.
    if (uPostType == 9)
    {
        vec4 source = texture(uSceneTex, uv);
        vec2 texel = 1.0 / vec2(textureSize(uSceneTex, 0));
        const vec2 directions[8] = vec2[8](
            vec2(1.0, 0.0), vec2(-1.0, 0.0), vec2(0.0, 1.0), vec2(0.0, -1.0),
            vec2(0.7071, 0.7071), vec2(-0.7071, 0.7071), vec2(0.7071, -0.7071), vec2(-0.7071, -0.7071));
        vec3 glow = vec3(0.0);
        for (int i = 0; i < 8; ++i)
        {
            vec3 nearColor = texture(uSceneTex, clamp(uv + directions[i] * texel * 2.0, 0.0, 1.0)).rgb;
            vec3 farColor = texture(uSceneTex, clamp(uv + directions[i] * texel * 5.5, 0.0, 1.0)).rgb;
            float nearPeak = max(nearColor.r, max(nearColor.g, nearColor.b));
            float farPeak = max(farColor.r, max(farColor.g, farColor.b));
            glow += nearColor * smoothstep(0.72, 0.96, nearPeak) * 0.65;
            glow += farColor * smoothstep(0.72, 0.96, farPeak) * 0.35;
        }
        outColor = vec4(clamp(source.rgb + glow * (I / 8.0), 0.0, 1.0), source.a);
        return;
    }

    // fallback
    outColor = texture(uSceneTex, uv);
}
