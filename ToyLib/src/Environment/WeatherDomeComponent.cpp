#include "Environment/WeatherDomeComponent.h"
#include "Environment/EnvironmentSystem.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Render/RenderItemPayloads.h"
#include <cmath>

namespace toy {
void WeatherDomeComponent::FillSkyPayload(SkyDomePayload& sky) const
{
    const auto& env = *GetOwner()->GetApp()->GetEnvironmentSystem();
    const auto& state = env.State();
    // 雲の動きには演出の経過秒数を 60 秒周期にした値、昼夜の変化にはゲーム内の時刻を使う。
    sky.skyTime = std::fmod(env.EffectSeconds(), 60.f) / 60.f;
    sky.skyTimeOfDay = state.timeOfDay;
    sky.skyWeatherType = static_cast<int>(env.Settings().weather.type);
    sky.skySunDir = state.sunDirection;
    sky.skyMoonDir = state.moonDirection;
    sky.skyRawSkyColor = state.skyColor;
    sky.skyRawCloudColor = state.cloudColor;
}
} // namespace toy
