#include "Environment/EnvironmentSystem.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"

namespace toy {
EnvironmentSystem::EnvironmentSystem(Application& app) : mApp(app) {}
EnvironmentSystem::~EnvironmentSystem() = default;

void EnvironmentSystem::Configure(const EnvironmentSettings& settings)
{
    if (!mActive)
    {
        auto lm = mApp.GetRenderer()->GetLightingManager();
        mPrevious = EnvironmentSettings::Lighting{LightingMode::Manual, lm->GetDirectionalLight(),
                                                   lm->GetAmbientColor(), lm->GetSunIntensity()};
        mPreviousFog = lm->GetFogInfo();
        mActive = true;
    }
    mSettings = settings;
    Update(0);
}

void EnvironmentSystem::SetSky(SkyMode mode)
{
    auto settings = mSettings;
    settings.sky = mode;
    Configure(settings);
}

void EnvironmentSystem::SetWeather(WeatherType type, float intensity)
{
    auto settings = mSettings;
    settings.weather.type = type;
    settings.weather.intensity = intensity;
    Configure(settings);
}

void EnvironmentSystem::Update(float dt)
{
    if (!mActive) return;
    mSeconds += dt;
    mState = EvaluateEnvironment(mSettings, mApp.GetTimeOfDaySystem()->GetGameTime());
    auto lm = mApp.GetRenderer()->GetLightingManager();
    lm->SetDirectionalLight(mState.sun);
    lm->SetAmbientColor(mState.ambient);
    lm->SetSunIntensity(mState.sunIntensity);
    lm->SetFogInfo(mState.fog);
}

void EnvironmentSystem::Clear()
{
    if (!mActive) return;
    auto lm = mApp.GetRenderer()->GetLightingManager();
    lm->SetDirectionalLight(mPrevious->sun);
    lm->SetAmbientColor(mPrevious->ambient);
    lm->SetSunIntensity(mPrevious->intensity);
    lm->SetFogInfo(mPreviousFog);
    mPrevious.reset();
    mActive = false;
    mSeconds = 0;
    mSettings = {};
    mState = {};
}
} // namespace toy
