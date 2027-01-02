#include "Environment/EnvironmentSystem.h"
#include "Engine/Core/Application.h"
#include "Engine/Core/Actor.h"
#include "Environment/WeatherOverlayComponent.h"
#include "Environment/WeatherDomeComponent.h"
#include "Environment/SpaceDomeComponent.h"
#include "Render/IRenderer.h"

namespace toy {
EnvironmentSystem::EnvironmentSystem(Application& app) : mApp(app) {}
EnvironmentSystem::~EnvironmentSystem() = default;

void EnvironmentSystem::Configure(const EnvironmentSettings& settings)
{
    Restore({settings, {}, mSeconds});
}

void EnvironmentSystem::Restore(const EnvironmentSnapshot& snapshot)
{
    // プレビュー中の再設定で、元の照明を途中の計算結果で上書きしないようにする。
    if (!mActive)
    {
        auto lm = mApp.GetRenderer()->GetLightingManager();
        mPrevious = EnvironmentSettings::Lighting{LightingMode::Manual, lm->GetDirectionalLight(),
                                                   lm->GetAmbientColor(), lm->GetSunIntensity()};
        mPreviousFog = lm->GetFogInfo();
        mActive = true;
    }
    mSeconds = snapshot.effectSeconds;
    mTransition = snapshot.transition;
    mSettings = snapshot.settings;
    SyncViews();
    Update(0);
}

void EnvironmentSystem::SetSky(SkyMode mode)
{
    auto snapshot = Capture();
    snapshot.settings.sky = mode;
    Restore(snapshot);
}

void EnvironmentSystem::SetWeather(WeatherType type, float intensity)
{
    auto settings = mSettings;
    settings.weather.type = type;
    settings.weather.intensity = intensity;
    Configure(settings);
}

void EnvironmentSystem::TransitionWeather(WeatherType type, float intensity, float durationSec)
{
    if (!mActive)
    {
        SetWeather(type, intensity);
        return;
    }
    mTransition.Begin(mSettings, mState, type, intensity, durationSec);
    Update(0.f);
}

// 設定変更時だけ必要な描画レイヤーを作り、不要になった参照は即座に外す。
void EnvironmentSystem::SyncViews()
{
    auto sync = [this]<class T>(std::unique_ptr<StandaloneActor>& actor, bool enabled) {
        if (!enabled)
        {
            actor.reset();
        }
        else if (!actor)
        {
            actor = std::make_unique<StandaloneActor>(&mApp);
            actor->CreateComponent<T>();
        }
    };
    const bool space = mSettings.sky == SkyMode::Space;
    sync.operator()<WeatherDomeComponent>(mSky, mSettings.sky == SkyMode::Weather);
    sync.operator()<WeatherOverlayComponent>(mScreen, !space && mSettings.weather.overlay);
    sync.operator()<SpaceDomeComponent>(mSpace, space);
    if (mSpace)
    {
        mSpace->GetComponent<SpaceDomeComponent>()->SetSettings(mSettings.space);
    }
}

void EnvironmentSystem::Update(float dt)
{
    if (!mActive)
    {
        return;
    }
    mSeconds += dt;
    // StandaloneActor は ActorManager の更新対象外。星空の回転だけはここで進める。
    if (mSpace && dt > 0)
    {
        mSpace->Tick(dt);
    }
    mState = mTransition.Advance(mSettings, mApp.GetTimeOfDaySystem()->GetGameTime(), dt);
    auto lm = mApp.GetRenderer()->GetLightingManager();
    lm->SetDirectionalLight(mState.sun);
    lm->SetAmbientColor(mState.ambient);
    lm->SetSunIntensity(mState.sunIntensity);
    lm->SetFogInfo(mState.fog);
}

void EnvironmentSystem::Clear()
{
    if (!mActive)
    {
        return;
    }
    auto lm = mApp.GetRenderer()->GetLightingManager();
    lm->SetDirectionalLight(mPrevious->sun);
    lm->SetAmbientColor(mPrevious->ambient);
    lm->SetSunIntensity(mPrevious->intensity);
    lm->SetFogInfo(mPreviousFog);
    mSky.reset();
    mSpace.reset();
    mScreen.reset();
    mPrevious.reset();
    mActive = false;
    mSeconds = 0;
    mTransition = {};
    mSettings = {};
    mState = {};
}
} // namespace toy
