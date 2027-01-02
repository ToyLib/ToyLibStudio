#pragma once
#include "Environment/WeatherDomeParams.h"
#include "Environment/TimeOfDaySystem.h"
#include "Environment/WeatherTypes.h"
#include "Render/LightingManager.h"

namespace toy {
// 星の密度・明るさと星雲の強さを調整する。rotationSpeed は背景の角速度（ラジアン毎秒）。
struct SpaceDomeSettings
{
    bool operator==(const SpaceDomeSettings&) const = default;
    float starDensity{0.8f};
    float starBrightness{1.2f};
    float nebulaStrength{0.5f};
    float rotationSpeed{0.01f}; // radians per second
};

// None は空だけを消す。空の種類にかかわらず照明モードを選択できる。
enum class SkyMode { None, Weather, Space };
enum class LightingMode { Manual, Automatic };

struct EnvironmentSettings
{
    SkyMode sky{SkyMode::Weather};
    SpaceDomeSettings space;
    struct Weather
    {
        WeatherType type{WeatherType::CLEAR};
        float intensity{1.f}; // 画面の降水・霧の量。0..1
        bool overlay{true};
    } weather;
    // Automatic は時刻と天候に応じて光源の向き、拡散色、強度、環境光、霧色を計算する。
    // Manual は指定値を使用する。いずれの場合も霧の距離設定は有効。
    struct Lighting
    {
        LightingMode mode{LightingMode::Automatic};
        DirectionalLight sun;
        Vector3 ambient{.5f,.5f,.5f};
        float intensity{1.f};
    } lighting;
    // 終了距離だけに distanceScale と任意の天候係数を掛ける。base は毎回の計算の基準値。
    struct Fog
    {
        FogInfo base;
        float distanceScale{1.f};
        bool weatherDistance{};
    } fog;
};

struct EnvironmentState
{
    WeatherDomeParams dome{};
    float timeOfDay{};
    // 光が進む方向を格納する。観測者から天体を見上げる方向は符号を反転して求める。
    Vector3 sunDirection, moonDirection, skyColor, cloudColor;
    DirectionalLight sun;
    Vector3 ambient;
    float sunIntensity{};
    FogInfo fog;
    // flare は天候が許可する強さ。画面内に太陽があるか、遮られていないかは描画時に判定する。
    struct Overlay
    {
        float rain{}, mist{}, snow{}, flare{};
    } overlay;
};

float EnvironmentFogFar(const EnvironmentSettings::Fog& fog, WeatherType type);
// 同じ設定と時刻から描画機器を使わずに結果を求める。時計や照明の状態は変更しない。
EnvironmentState EvaluateEnvironment(const EnvironmentSettings& settings, const GameTime& time);
} // namespace toy
