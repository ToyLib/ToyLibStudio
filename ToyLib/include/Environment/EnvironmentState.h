#pragma once
#include "Environment/TimeOfDaySystem.h"
#include "Environment/WeatherTypes.h"
#include "Render/LightingManager.h"

namespace toy {
// 星の密度・明るさと星雲の強さを調整する。rotationSpeed は背景の角速度（ラジアン毎秒）。
struct SpaceDomeSettings
{
    float starDensity    { 0.8f };
    float starBrightness { 1.2f };
    float nebulaStrength { 0.5f };
    float rotationSpeed  { 0.01f }; // radians per second
};

enum class SkyMode { None, Weather, Space };
enum class LightingMode { Manual, Automatic };

struct EnvironmentSettings
{
    SkyMode sky = SkyMode::Weather;
    SpaceDomeSettings space;
    struct Weather
    {
        WeatherType type = WeatherType::CLEAR;
        float intensity = 1.f; // 画面の降水・霧の量。0..1
        bool overlay = true;
    } weather;
    struct Lighting
    {
        LightingMode mode = LightingMode::Automatic;
        DirectionalLight sun;
        Vector3 ambient{.5f,.5f,.5f};
        float intensity = 1.f;
    } lighting;
    struct Fog
    {
        FogInfo base;
        float distanceScale = 1.f;
        bool weatherDistance = false;
    } fog;
};

struct EnvironmentState
{
    float timeOfDay = 0.f;
    Vector3 sunDirection, moonDirection, skyColor, cloudColor;
    DirectionalLight sun;
    Vector3 ambient;
    float sunIntensity = 0.f;
    FogInfo fog;
    struct Overlay
    {
        float rain = 0, mist = 0, snow = 0, flare = 0;
    } overlay;
};

float EnvironmentFogFar(const EnvironmentSettings::Fog& fog, WeatherType type);
EnvironmentState EvaluateEnvironment(const EnvironmentSettings& settings, const GameTime& time);
} // namespace toy
