#pragma once
#include "Environment/EnvironmentState.h"
#include <memory>
#include <optional>

namespace toy {
class Application;
class StandaloneActor;

// Application が所有する。Configure までゲームの照明を上書きしない。
class EnvironmentSystem
{
public:
    explicit EnvironmentSystem(Application& app);
    ~EnvironmentSystem();
    void Configure(const EnvironmentSettings& settings);
    void SetSky(SkyMode mode);
    void SetWeather(WeatherType type, float intensity = 1.f);
    void Clear();
    bool Active() const { return mActive; }
    const EnvironmentSettings& Settings() const { return mSettings; }
    const EnvironmentState& State() const { return mState; }
    float EffectSeconds() const { return mSeconds; }

private:
    friend class Application;
    void Update(float dt);
    void SyncViews();
    std::unique_ptr<StandaloneActor> mSky, mScreen, mSpace;
    Application& mApp;
    bool mActive = false;
    float mSeconds = 0;
    EnvironmentSettings mSettings{};
    EnvironmentState mState{};
    std::optional<EnvironmentSettings::Lighting> mPrevious;
    FogInfo mPreviousFog;
};
} // namespace toy
