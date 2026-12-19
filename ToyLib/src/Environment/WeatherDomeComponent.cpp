#include "Environment/EnvironmentState.h"
// Environment/WeatherDomeComponent.cpp
#include "Environment/WeatherDomeComponent.h"

#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"
#include "Render/RenderItem.h"
#include "Render/RenderQueue.h"
#include "Environment/TimeOfDaySystem.h"
#include "Render/LightingManager.h"
#include "Asset/Geometry/VertexArray.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

namespace toy {

//==============================================================
// ctor
//==============================================================
WeatherDomeComponent::WeatherDomeComponent(Actor* owner, int drawOrder)
    : SkyDomeComponent(owner, drawOrder, VisualLayer::Sky)
{
    mMoonDir.Normalize();

    if (mLightingManager)
    {
        ++mLightingManager->mWeatherDomeCount;
    }
}

WeatherDomeComponent::~WeatherDomeComponent()
{
    // 無効化時にドーム数を減らしているため、破棄時は有効なドームだけを集計から外す。
    if (mWeatherEnabled && mLightingManager)
    {
        --mLightingManager->mWeatherDomeCount;
    }
}

//==============================================================
// 天候固有の描画パラメータ
void WeatherDomeComponent::FillSkyPayload(SkyDomePayload& sky) const
{
    const float sec = static_cast<float>(SDL_GetTicks()) / 1000.0f;
    sky.skyTime = std::fmod(sec, 60.0f) / 60.0f;

    sky.skyTimeOfDay     = std::fmod(mTime, 1.0f);
    sky.skyWeatherType   = static_cast<int>(mWeatherType);
    sky.skySunDir        = mSunDir;
    sky.skyMoonDir       = mMoonDir;
    sky.skyRawSkyColor   = mRawSkyColor;
    sky.skyRawCloudColor = mRawCloudColor;
}

//======================================
// SmoothStep
//======================================
void WeatherDomeComponent::SetWeatherEnabled(bool enabled)
{
    if (enabled == mWeatherEnabled)
    {
        return;
    }
    mWeatherEnabled = enabled;
    SetVisible(enabled);
    if (mLightingManager)
    {
        mLightingManager->mWeatherDomeCount += enabled ? 1 : -1;
    }
}

void WeatherDomeComponent::OnUpdate(float deltaTime)
{
    if (!mWeatherEnabled)
    {
        return;
    }
    (void)deltaTime;

    auto* app = GetOwner()->GetApp();
    if (!app)
    {
        return;
    }

    auto* timeSystem = app->GetTimeOfDaySystem();
    if (!timeSystem)
    {
        return;
    }

    EnvironmentSettings settings;
    settings.weather.type = mWeatherType;
    const auto state = EvaluateEnvironment(settings, timeSystem->GetGameTime());
    mTime = state.timeOfDay;
    mSunDir = state.sunDirection;
    mMoonDir = state.moonDirection;
    mRawSkyColor = state.skyColor;
    mRawCloudColor = state.cloudColor;
    if (mLightingManager)
    {
        mLightingManager->SetSunIntensity(state.sunIntensity);
        mLightingManager->SetLightDirection(state.sun.Position, state.sun.Target);
        mLightingManager->SetLightDiffuseColor(state.sun.DiffuseColor);
        mLightingManager->SetAmbientColor(state.ambient);
        mLightingManager->SetFogColor(state.fog.Color);
    }
}
} // namespace toy
