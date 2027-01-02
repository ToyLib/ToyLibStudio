#include "Environment/WeatherTransition.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace toy {
namespace {
WeatherDomeParams EvaluateDome(WeatherType weather, const EnvironmentState& state)
{
    const auto overcast = Vector3::Lerp(Vector3(.4f, .4f, .5f), state.skyColor, .3f);
    switch (weather)
    {
    case WeatherType::SIMPLE:
        return {.gradient = state.skyColor, .cloud = state.cloudColor,
                .opacity = 0.f, .hazeHeight = .09f, .simpleStars = .45f};
    case WeatherType::CLEAR:
        return {.gradient = state.skyColor, .cloud = state.cloudColor,
                .hazeHeight = .17f, .celestial = 1.f};
    case WeatherType::CLOUDY:
        return {.gradient = overcast * .4f, .cloud = Vector3(.6f, .6f, .6f), .skyOffset = .18f,
                .thresholdLow = .20f, .thresholdHigh = .55f, .hazeHeight = .26f};
    case WeatherType::RAIN:
        return {.gradient = overcast * .35f, .cloud = Vector3(.5f, .5f, .5f),
                .thresholdLow = .15f, .thresholdHigh = .45f, .coverage = .4f, .hazeHeight = .42f};
    case WeatherType::STORM:
        return {.cloud = Vector3(.7f, .7f, .7f), .skyOffset = .12f,
                .thresholdLow = .15f, .thresholdHigh = .45f, .coverage = .4f,
                .lightning = .8f, .hazeHeight = .57f};
    case WeatherType::SNOW:
        // 空色 .30 に雲色 .90 を 40% 混ぜ、雲の被覆率加算をまとめる。
        return {.cloud = Vector3(.9f, .9f, .9f), .skyOffset = .54f,
                .thresholdLow = .22f, .thresholdHigh = .50f, .coverage = .6f, .hazeHeight = .42f};
    }
    return {};
}

float SmoothStep(float edge0, float edge1, float x)
{
    float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

//======================================
// 1 日を 0〜1 に正規化した時刻から空色を求め、天候に応じて補正する。
//======================================
Vector3 GetSkyColor(float time, WeatherType weather)
{
    Vector3 night(0.02f, 0.03f, 0.08f);
    Vector3 day  (0.55f, 0.75f, 1.00f);
    Vector3 dusk (0.95f, 0.55f, 0.35f);

    time = fmodf(time, 1.0f);
    if (time < 0.0f)
    {
        time += 1.0f;
    }

    const float sunriseHour  = 6.0f;
    const float sunsetHour   = 18.0f;
    const float dawnSpanHour = 1.0f;
    const float duskSpanHour = 1.0f;

    const float sunriseT   = sunriseHour   / 24.0f;
    const float sunsetT    = sunsetHour    / 24.0f;
    const float dawnSpanT  = dawnSpanHour  / 24.0f;
    const float duskSpanT  = duskSpanHour  / 24.0f;

    const float tNightEnd1   = sunriseT - dawnSpanT;
    const float tDawnMid     = sunriseT;
    const float tDawnEnd     = sunriseT + dawnSpanT;
    const float tDuskStart   = sunsetT - duskSpanT;
    const float tDuskMid     = sunsetT;
    const float tNightStart2 = sunsetT + duskSpanT;

    auto smooth01 = [](float x)
    {
        x = Math::Clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    };

    Vector3 col;

    if (time < tNightEnd1 || time >= tNightStart2)
    {
        col = night;
    }
    else if (time < tDawnMid)
    {
        float u = (time - tNightEnd1) / (tDawnMid - tNightEnd1);
        u = smooth01(u);
        col = Vector3::Lerp(night, dusk, u);
    }
    else if (time < tDawnEnd)
    {
        float u = (time - tDawnMid) / (tDawnEnd - tDawnMid);
        u = smooth01(u);
        col = Vector3::Lerp(dusk, day, u);
    }
    else if (time < tDuskStart)
    {
        float dayMid = (tDawnEnd + tDuskStart) * 0.5f;
        float w = 1.0f - fabsf(time - dayMid) / (tDuskStart - tDawnEnd);
        w = Math::Clamp(w, 0.0f, 1.0f);
        float bright = 0.9f + 0.1f * smooth01(w);
        col = day * bright;
    }
    else if (time < tDuskMid)
    {
        float u = (time - tDuskStart) / (tDuskMid - tDuskStart);
        u = smooth01(u);
        col = Vector3::Lerp(day, dusk, u);
    }
    else
    {
        float u = (time - tDuskMid) / (tNightStart2 - tDuskMid);
        u = smooth01(u);
        col = Vector3::Lerp(dusk, night, u);
    }

    // SIMPLE/CLEAR はベース空色をそのまま使う
    // CLOUDY/RAIN/STORM/SNOW は曇天寄りに補正
    const bool overcastWeather =
        (weather == WeatherType::CLOUDY) ||
        (weather == WeatherType::RAIN)   ||
        (weather == WeatherType::STORM)  ||
        (weather == WeatherType::SNOW);

    if (overcastWeather)
    {
        Vector3 overcast(0.65f, 0.68f, 0.72f);

        float overcastStrength = 0.75f;
        col = Vector3::Lerp(col, overcast, overcastStrength);

        float g = (col.x + col.y + col.z) / 3.0f;
        Vector3 gray(g, g, g);

        float desat = 0.6f;
        col = Vector3::Lerp(col, gray, desat);
    }

    return col;
}

//======================================
// GetCloudColor
//  - 雲色そのものは時間帯ベースで返す
//  - SIMPLE でも値は返してよい（shader 側で cloudAlpha=0 にするため）
//======================================
Vector3 GetCloudColor(float time, WeatherType weather)
{
    Vector3 dayColor   (0.95f, 0.98f, 1.00f);
    Vector3 duskColor  (1.00f, 0.75f, 0.55f);
    Vector3 nightColor (0.16f, 0.18f, 0.26f);

    time = fmodf(time, 1.0f);
    if (time < 0.0f)
    {
        time += 1.0f;
    }

    const float sunriseHour  = 5.0f;
    const float sunsetHour   = 18.0f;
    const float dawnSpanHour = 1.0f;
    const float duskSpanHour = 1.0f;

    const float sunriseT   = sunriseHour   / 24.0f;
    const float sunsetT    = sunsetHour    / 24.0f;
    const float dawnSpanT  = dawnSpanHour  / 24.0f;
    const float duskSpanT  = duskSpanHour  / 24.0f;

    const float tNightEnd1   = sunriseT - dawnSpanT;
    const float tDawnMid     = sunriseT;
    const float tDawnEnd     = sunriseT + dawnSpanT;
    const float tDuskStart   = sunsetT - duskSpanT;
    const float tDuskMid     = sunsetT;
    const float tNightStart2 = sunsetT + duskSpanT;

    auto smooth01 = [](float x)
    {
        x = Math::Clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    };

    Vector3 col;

    if (time < tNightEnd1 || time >= tNightStart2)
    {
        col = nightColor;
    }
    else if (time < tDawnMid)
    {
        float u = (time - tNightEnd1) / (tDawnMid - tNightEnd1);
        u = smooth01(u);
        col = Vector3::Lerp(nightColor, duskColor, u);
    }
    else if (time < tDawnEnd)
    {
        float u = (time - tDawnMid) / (tDawnEnd - tDawnMid);
        u = smooth01(u);
        col = Vector3::Lerp(duskColor, dayColor, u);
    }
    else if (time < tDuskStart)
    {
        col = dayColor;
    }
    else if (time < tDuskMid)
    {
        float u = (time - tDuskStart) / (tDuskMid - tDuskStart);
        u = smooth01(u);
        col = Vector3::Lerp(dayColor, duskColor, u);
    }
    else
    {
        float u = (time - tDuskMid) / (tNightStart2 - tDuskMid);
        u = smooth01(u);
        col = Vector3::Lerp(duskColor, nightColor, u);
    }

    float nightFactor = 0.0f;
    if (time < tNightEnd1)
    {
        nightFactor = 1.0f - (time / tNightEnd1);
    }
    else if (time >= tNightStart2)
    {
        nightFactor = (time - tNightStart2) / (1.0f - tNightStart2);
    }
    nightFactor = Math::Clamp(nightFactor, 0.0f, 1.0f);

    bool badWeather =
        (weather == WeatherType::CLOUDY) ||
        (weather == WeatherType::RAIN)   ||
        (weather == WeatherType::STORM)  ||
        (weather == WeatherType::SNOW);

    if (badWeather && nightFactor > 0.0f)
    {
        Vector3 darkTarget(0.08f, 0.09f, 0.12f);

        float darkStrength = 0.4f;
        switch (weather)
        {
            case WeatherType::CLOUDY: darkStrength = 0.6f; break;
            case WeatherType::RAIN:   darkStrength = 0.8f; break;
            case WeatherType::STORM:  darkStrength = 0.9f; break;
            case WeatherType::SNOW:   darkStrength = 0.5f; break;
            case WeatherType::SIMPLE:
            case WeatherType::CLEAR:
            default:
                break;
        }

        float w = nightFactor * darkStrength;

        col = Vector3::Lerp(col, darkTarget, w);

        float g = (col.x + col.y + col.z) / 3.0f;
        Vector3 gray(g, g, g);
        float desat = 0.4f * nightFactor;
        col = Vector3::Lerp(col, gray, desat);
    }

    return col;
}

//======================================
// 空と雲の色から地平線の霧色を計算する
//======================================
Vector3 ComputeFogFromSky(float timeOfDay, WeatherType weather, const EnvironmentState& state)
{
    Vector3 overcastBase(0.4f, 0.4f, 0.5f);

    // SIMPLE/CLEAR は sky color ベースをそのまま活かす
    // CLOUDY は少しだけ残す
    // RAIN/STORM/SNOW は overcastBase 寄り
    float weatherFade = 1.0f;
    switch (weather)
    {
        case WeatherType::SIMPLE:
        case WeatherType::CLEAR:
            weatherFade = 1.0f;
            break;

        case WeatherType::CLOUDY:
            weatherFade = 0.25f;
            break;

        case WeatherType::RAIN:
        case WeatherType::STORM:
        case WeatherType::SNOW:
            weatherFade = 0.0f;
            break;

        default:
            weatherFade = 1.0f;
            break;
    }

    Vector3 baseSky = Vector3::Lerp(overcastBase, state.skyColor, weatherFade);

    float t = 0.1f;
    Vector3 skyHorizon = Vector3::Lerp(baseSky * 0.6f, baseSky, t);

    Vector3 cloudColor = state.cloudColor;
    float cloudMix = 0.0f;

    switch (weather)
    {
        case WeatherType::SIMPLE:
            cloudMix    = 0.10f;
            break;

        case WeatherType::CLEAR:
            cloudMix    = 0.20f;
            break;

        case WeatherType::CLOUDY:
            cloudMix    = 0.50f;
            skyHorizon = Vector3::Lerp(skyHorizon, Vector3(0.3f, 0.3f, 0.32f), 0.4f);
            break;

        case WeatherType::RAIN:
            cloudMix    = 0.70f;
            skyHorizon  = Vector3(0.20f, 0.20f, 0.21f);
            cloudColor  = skyHorizon;
            break;

        case WeatherType::STORM:
            cloudMix    = 0.90f;
            skyHorizon  = Vector3(0.12f, 0.12f, 0.13f);
            cloudColor  = skyHorizon;
            break;

        case WeatherType::SNOW:
            cloudMix    = 0.90f;
            skyHorizon  = Vector3(0.80f, 0.80f, 0.82f);
            cloudColor  = skyHorizon;
            break;

        default:
            cloudMix    = 0.20f;
            break;
    }

    Vector3 fog = Vector3::Lerp(skyHorizon, cloudColor, cloudMix);

    float nightFactor = 0.0f;
    if (timeOfDay < 0.25f)
    {
        nightFactor = (0.25f - timeOfDay) / 0.25f;
    }
    else if (timeOfDay > 0.75f)
    {
        nightFactor = (timeOfDay - 0.75f) / 0.25f;
    }

    fog *= (1.0f - 0.6f * nightFactor);

    return fog;
}
} // namespace

float EnvironmentFogFar(const EnvironmentSettings::Fog& fog, WeatherType type)
{
    const float factor = fog.weatherDistance ? WeatherFogFactor(type) : 1.f;
    const float far = fog.base.MaxDist * fog.distanceScale * factor;
    const float near = fog.base.MinDist;
    // 視程を縮めても霧の区間は正の幅を保つ。大きな値では微小な加算が丸められるため nextafter も使う。
    if (far <= near)
    {
        return std::max(near + .001f, std::nextafter(near, std::numeric_limits<float>::max()));
    }
    return std::min(far, std::numeric_limits<float>::max());
}

// 時刻と環境設定から空、照明、霧、画面効果を一緒に評価し、描画側で共有する状態を返す。
EnvironmentState EvaluateEnvironment(const EnvironmentSettings& settings, const GameTime& time)
{
    EnvironmentState state{};
    state.sun = settings.lighting.sun;
    state.ambient = settings.lighting.ambient;
    state.sunIntensity = settings.lighting.intensity;
    state.fog = settings.fog.base;
    const auto weather = settings.weather.type;
    state.fog.MaxDist = EnvironmentFogFar(settings.fog, weather);
    const float timeOfDay = state.timeOfDay = time.GetTimeOfDay01();
    if (settings.weather.overlay && settings.sky != SkyMode::Space)
    {
        const float amount = std::clamp(settings.weather.intensity, 0.f, 1.f);
        switch (weather)
        {
            case WeatherType::SIMPLE: break;
            case WeatherType::CLEAR: state.overlay.flare = 1.f; break;
            case WeatherType::CLOUDY: state.overlay.mist = .1f * amount; break;
            case WeatherType::RAIN: state.overlay = {.4f * amount, .3f * amount}; break;
            case WeatherType::STORM: state.overlay = {.7f * amount, .4f * amount}; break;
            case WeatherType::SNOW: state.overlay = {0, .6f * amount, .8f * amount}; break;
        }
    }
    // 6 時を角度の原点とし、月は太陽から半周ずらす。高さと傾きは天体ごとに調整する。
    float sunAngle  = Math::TwoPi * (timeOfDay - 0.25f);
    float moonAngle = sunAngle + Math::Pi;

    const float sunElevationScale  = 0.6f;
    const float sunVerticalOffset  = -0.1f;
    const float sunSideOffset      = 0.4f;

    const float moonElevationScale = 0.5f;
    const float moonVerticalOffset = 0.05f;
    const float moonSideOffset     = 0.4f;

    state.sunDirection = Vector3(
        -cosf(sunAngle),
        -sinf(sunAngle) * sunElevationScale + sunVerticalOffset,
        sunSideOffset * sinf(sunAngle)
    );
    state.sunDirection.Normalize();

    state.moonDirection = Vector3(
        -cosf(moonAngle),
        -sinf(moonAngle) * moonElevationScale + moonVerticalOffset,
        moonSideOffset * sinf(moonAngle)
    );
    state.moonDirection.Normalize();

    //==============================================================
    // 空色・雲色
    //==============================================================
    state.skyColor   = GetSkyColor(timeOfDay, weather);
    state.cloudColor = GetCloudColor(timeOfDay, weather);
    state.dome = EvaluateDome(weather, state);

    //==============================================================
    // 天気による全体減衰
    //  - SIMPLE は演出なしだが、明るさは CLEAR と同等でよい
    //==============================================================
    float weatherDim = 1.0f;
    switch (weather)
    {
        case WeatherType::SIMPLE:  weatherDim = 1.0f; break;
        case WeatherType::CLEAR:   weatherDim = 1.0f; break;
        case WeatherType::CLOUDY:  weatherDim = 0.7f; break;
        case WeatherType::RAIN:    weatherDim = 0.5f; break;
        case WeatherType::STORM:   weatherDim = 0.3f; break;
        case WeatherType::SNOW:    weatherDim = 0.6f; break;
        default:                   weatherDim = 1.0f; break;
    }

    //==============================================================
    // 昼夜の強さ
    //==============================================================
    float dayStrength =
        SmoothStep(0.15f, 0.25f, timeOfDay) *
        (1.0f - SmoothStep(0.75f, 0.85f, timeOfDay));
    float nightStrength = 1.0f - dayStrength;

    //==============================================================
    // ライティング更新
    //  - 昼は太陽、夜は月方向
    //  - SIMPLE で空に天体を描かない場合も、地上の明るさは昼夜に合わせる。
    //==============================================================
    if (settings.lighting.mode == LightingMode::Automatic)
    {
        state.sunIntensity = dayStrength;

        Vector3 lightDir;
        constexpr float moonSwitch = 0.01f;
        // 地平線から高度約 8.6 度まで太陽の影をフェード。月影も光源切替時にゼロにする。
        state.sun.ShadowStrength = dayStrength > moonSwitch
            ? SmoothStep(0.0f, 0.15f, -state.sunDirection.y)
            : 1.0f - SmoothStep(0.0f, moonSwitch, dayStrength);
        if (dayStrength > moonSwitch)
        {
            lightDir = Vector3(-state.sunDirection.x, -state.sunDirection.y, -state.sunDirection.z);
        }
        else
        {
            lightDir = Vector3(-state.moonDirection.x, -state.moonDirection.y, -state.moonDirection.z);
        }
        state.sun.LookAt(lightDir, Vector3::Zero);

        Vector3 sunColor  = Vector3(1.0f, 0.95f, 0.8f);
        Vector3 moonColor = Vector3(0.25f, 0.35f, 0.5f);
        Vector3 finalLightColor =
            (sunColor * dayStrength + moonColor * nightStrength) * weatherDim;
        state.sun.DiffuseColor = finalLightColor;

        Vector3 dayAmbient   = Vector3(0.7f, 0.7f, 0.7f);
        Vector3 nightAmbient = Vector3(0.25f, 0.2f, 0.3f);
        Vector3 finalAmbient =
            (dayAmbient * dayStrength + nightAmbient * nightStrength) * weatherDim;
        state.ambient = finalAmbient;
        state.fog.Color = ComputeFogFromSky(timeOfDay, weather, state);
    }

    return state;
}

float detail::WeatherTransition::Progress() const
{
    return mElapsed >= mDuration ? 1.f : SmoothStep(0.f, mDuration, mElapsed);
}

detail::WeatherTransition::Weights detail::WeatherTransition::CurrentWeights(WeatherType target) const
{
    auto weights = mFrom;
    const float t = Progress();
    for (auto& weight : weights)
    {
        weight *= 1.f - t;
    }
    weights.at(static_cast<std::size_t>(target)) += t;
    return weights;
}

void detail::WeatherTransition::Begin(EnvironmentSettings& settings, const EnvironmentState& current,
                                      WeatherType type, float intensity, float durationSec)
{
    if (settings.weather.type == type && settings.weather.intensity == intensity)
    {
        return;
    }
    mFrom = CurrentWeights(settings.weather.type);
    mOverlay = current.overlay;
    mElapsed = 0.f;
    mDuration = std::isfinite(durationSec) && durationSec > 0.f ? durationSec : 0.f;
    settings.weather.type = type;
    settings.weather.intensity = intensity;
}

EnvironmentState detail::WeatherTransition::Advance(const EnvironmentSettings& settings,
                                                     const GameTime& time, float dt)
{
    mElapsed = std::min(mDuration, mElapsed + std::max(0.f, dt));
    if (mElapsed >= mDuration)
    {
        return EvaluateEnvironment(settings, time);
    }

    // 開始時の混合を同じ時刻で再評価する。天体の方向と影の強さは全天候共通。
    auto result = EvaluateEnvironment(settings, time);
    const float t = Progress();
    const auto target = result.overlay;
    result.overlay = {Math::Lerp(mOverlay.rain, target.rain, t),
                      Math::Lerp(mOverlay.mist, target.mist, t),
                      Math::Lerp(mOverlay.snow, target.snow, t),
                      Math::Lerp(mOverlay.flare, target.flare, t)};
    if (!settings.weather.overlay || settings.sky == SkyMode::Space)
    {
        result.overlay = {};
    }
    const auto weights = CurrentWeights(settings.weather.type);
    float total = weights.at(static_cast<std::size_t>(settings.weather.type));
    for (std::size_t i = 0; i < weights.size(); ++i)
    {
        const auto type = static_cast<WeatherType>(i);
        if (type == settings.weather.type || weights[i] <= 0.f)
        {
            continue;
        }
        auto source = settings;
        source.weather.type = type;
        const auto other = EvaluateEnvironment(source, time);
        total += weights[i];
        const float fraction = weights[i] / total;
        auto blend = [fraction](float& value, float sample)
        {
            value = Math::Lerp(value, sample, fraction);
        };
        auto color = [fraction](Vector3& value, const Vector3& sample)
        {
            value = Vector3::Lerp(value, sample, fraction);
        };
        color(result.skyColor, other.skyColor);
        color(result.cloudColor, other.cloudColor);
        if (settings.lighting.mode == LightingMode::Automatic)
        {
            color(result.ambient, other.ambient);
            color(result.sun.DiffuseColor, other.sun.DiffuseColor);
            color(result.fog.Color, other.fog.Color);
        }
        if (settings.fog.weatherDistance)
        {
            blend(result.fog.MaxDist, other.fog.MaxDist);
        }
        auto& dome = result.dome;
        const auto& sample = other.dome;
        color(dome.gradient, sample.gradient);
        color(dome.cloud, sample.cloud);
        blend(dome.skyOffset, sample.skyOffset);
        blend(dome.thresholdLow, sample.thresholdLow);
        blend(dome.thresholdHigh, sample.thresholdHigh);
        blend(dome.coverage, sample.coverage);
        blend(dome.opacity, sample.opacity);
        blend(dome.lightning, sample.lightning);
        blend(dome.hazeHeight, sample.hazeHeight);
        blend(dome.celestial, sample.celestial);
        blend(dome.simpleStars, sample.simpleStars);
    }
    return result;
}
} // namespace toy
