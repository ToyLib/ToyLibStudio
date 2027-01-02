#include "KitWorld/Light/LocalLightRuntime.h"
#include "KitWorld/Particle/ParticleRuntime.h"
#include "KitScene/Environment/EnvironmentRuntime.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "Environment/EnvironmentSystem.h"
#include "Engine/Core/Application.h"
#include "Engine/Core/Actor.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Render/IRenderer.h"
#include <algorithm>

namespace toy::kit {

WeatherType EnvironmentRuntime::CurrentWeather() const
{
    return mApp.GetEnvironmentSystem()->Settings().weather.type;
}

namespace {
void ApplyLighting(LightingManager& lm, const EnvironmentDesc& d)
{
    lm.SetAmbientColor(d.lighting.ambient);
    lm.SetDirectionalLight(d.lighting.sun);
    lm.SetSunIntensity(d.lighting.intensity);
    FogInfo fog = d.fog.base;
    fog.MaxDist = d.FogFar(d.weather.type);
    lm.SetFogInfo(fog);
}
} // namespace

EnvironmentRuntime::EnvironmentRuntime(Application& app, ScenePostEffect* postEffect)
    : mPostEffect(postEffect), mApp(app)
{
    auto lm = app.GetRenderer()->GetLightingManager();
    auto* system = app.GetEnvironmentSystem();
    if (system->Active())
    {
        mPreviousEnvironment = system->Capture();
    }
    mPreviousClock = *app.GetTimeOfDaySystem();
    mPrevious.lighting.sun = lm->GetDirectionalLight();
    mPrevious.lighting.intensity = lm->GetSunIntensity();
    mPrevious.lighting.ambient = lm->GetAmbientColor();
    mPrevious.fog.base = lm->GetFogInfo();
    mPrevious.time.running = app.GetTimeOfDaySystem()->IsRunning();
    mPrevious.time.scale = app.GetTimeOfDaySystem()->GetTimeScale();
    mSettings = mPrevious;
    mSettings.time.hour = app.GetTimeOfDaySystem()->GetHour();
    mSettings.time.minute = app.GetTimeOfDaySystem()->GetMinute();
    mSettings.sky = SkyType::None;
    mSettings.weather.overlay = false;
    if (mPreviousEnvironment)
    {
        const auto& e = mPreviousEnvironment->settings;
        mSettings.sky = e.sky;
        mSettings.space = e.space;
        mSettings.lighting.automatic = e.lighting.mode == LightingMode::Automatic;
        mSettings.weather.intensity = e.weather.intensity;
        mSettings.weather.overlay = e.weather.overlay;
        mSettings.weather.type = e.weather.type;
        mSettings.lighting.sun = e.lighting.sun;
        mSettings.lighting.intensity = e.lighting.intensity;
        mSettings.lighting.ambient = e.lighting.ambient;
        mSettings.fog.base = e.fog.base;
        mSettings.fog.distanceScale = e.fog.distanceScale;
        mSettings.fog.weatherEnabled = e.fog.weatherDistance;
    }
}

EnvironmentRuntime::~EnvironmentRuntime()
{
    if (!mApp.GetRenderer())
    {
        return;
    }
    auto* clock = mApp.GetTimeOfDaySystem();
    if (mSettings.time.restoreOnExit)
    {
        *clock = mPreviousClock;
    }
    else
    {
        clock->SetRunning(mPrevious.time.running);
        clock->SetTimeScale(mPrevious.time.scale);
    }
    auto* system = mApp.GetEnvironmentSystem();
    if (mPreviousEnvironment)
    {
        system->Restore(*mPreviousEnvironment);
    }
    else
    {
        system->Clear();
        ApplyLighting(*mApp.GetRenderer()->GetLightingManager(), mPrevious);
    }
}

void EnvironmentRuntime::Apply(bool setClock, std::optional<WeatherType> previewWeather)
{
    if (mPostEffect)
    {
        mPostEffect->SetEnvironmentEffect(mSettings.postEffect);
    }
    const auto& d = mSettings;
    if (mSyncMeshRendering)
    {
        mSyncMeshRendering(d.meshRendering);
    }
    auto* clock = mApp.GetTimeOfDaySystem();
    if (setClock)
    {
        clock->SetTime(d.time.hour, d.time.minute);
    }
    clock->SetTimeScale(d.time.scale);
    clock->SetRunning(d.time.running);
    EnvironmentSettings settings;
    settings.sky = d.sky;
    settings.space = d.space;
    settings.weather = {previewWeather.value_or(d.weather.type), d.weather.intensity, d.weather.overlay};
    settings.lighting = {d.ResolveAutomaticLighting() ? LightingMode::Automatic : LightingMode::Manual,
                         d.lighting.sun, d.lighting.ambient, d.lighting.intensity};
    settings.fog = d.ResolveFog();
    auto* system = mApp.GetEnvironmentSystem();
    if (previewWeather && *previewWeather == system->Settings().weather.type &&
        system->WeatherFadeRemaining() > 0.f)
    {
        auto snapshot = system->Capture();
        snapshot.settings = settings;
        system->Restore(snapshot);
    }
    else
    {
        system->Configure(settings);
    }
}

void EnvironmentRuntime::SetParticles(ParticleCatalog particles)
{
    mDefinitions = std::move(particles);
    RestartParticles();
}

void EnvironmentRuntime::RestartParticles()
{
    if (!mParticles.empty())
    {
        mApp.GetRenderer()->WaitIdle();
    }
    mParticles.resize(mSettings.particles.size());
    for (size_t i = 0; i < mParticles.size(); ++i)
    {
        const auto& ref = mSettings.particles[i];
        auto& actor = mParticles[i];
        if (!actor)
        {
            actor = std::make_unique<StandaloneActor>(&mApp);
        }
        actor->SetActorID(ref.type);
        auto* reuse = actor->GetComponent<ParticleComponent>();
        const auto it = mDefinitions.find(ref.type);
        if ((it == mDefinitions.end() || !AttachParticle(*actor, it->second, ref, reuse)) && reuse)
        {
            actor->RemoveComponent(reuse);
        }
    }
}

void EnvironmentRuntime::UpdateParticles(float deltaTime, const std::string& type)
{
    for (size_t i = 0; i < mParticles.size() && i < mSettings.particles.size(); ++i)
    {
        if (!type.empty() && mSettings.particles[i].type != type)
        {
            continue;
        }
        if (deltaTime > 0)
        {
            mParticles[i]->Tick(deltaTime);
        }
    }
}

void EnvironmentRuntime::Update(float deltaTime)
{
    UpdateParticles(deltaTime);
    if (mLightBlend.IsFinished())
    {
        return;
    }
    mLightBlend.Update(deltaTime);
    const auto& lights = mSettings.lighting.localLights;
    for (size_t i = 0; i < lights.size(); ++i)
    {
        const auto& desc = lights[i];
        const auto previous = mPreviousIntensities.find(desc.name);
        const float from = previous == mPreviousIntensities.end() ? 0.f : previous->second;
        Light(i)->SetIntensity(mLightBlend.IsFinished() ? desc.intensity :
            Math::Lerp(from, desc.intensity, mLightBlend.GetValue()));
    }
    if (mLightBlend.IsFinished())
    {
        mPreviousIntensities.clear();
    }
}

void EnvironmentRuntime::SetSettings(EnvironmentAsset asset, float duration)
{
    asset.desc.Validate();
    // 補間途中でも現在の光量からつなぎ、保存対象の設定には途中値を入れない。
    mPreviousIntensities.clear();
    if (duration > 0.f)
    {
        const auto& current = mSettings.lighting.localLights;
        for (size_t i = 0; i < current.size(); ++i)
        {
            if (current[i].enabled)
            {
                mPreviousIntensities.emplace(current[i].name, Light(i)->GetIntensity());
            }
        }
    }
    mLightBlend = Tween(duration, Ease::SmoothStep);
    const auto lights = std::move(asset.desc.lighting.localLights);
    mLights.clear();
    mSettings = std::move(asset.desc);
    SetParticles(std::move(asset.particles));
    mSettings.lighting.localLights.clear();
    for (const auto& l : lights)
    {
        AddLight(l);
    }
    // プリセット適用前の空と画面効果から、局所光と同じ秒数で遷移する。
    if (duration > 0.f)
    {
        const auto& weather = mSettings.weather;
        mApp.GetEnvironmentSystem()->TransitionWeather(weather.type, weather.intensity, duration);
        Apply(true, weather.type);
    }
    else
    {
        Apply(true);
    }
    Update(0);
}


bool EnvironmentRuntime::AddLight(const LocalLightDesc& light)
{
    if (!light.IsValid())
    {
        return false;
    }
    // 固定光源は更新不要。シーンが直接所有し、削除時に照明リストから即座に外す。
    auto actor = std::make_unique<Actor>(&mApp);
    mSettings.lighting.localLights.push_back(light);
    mLights.push_back(std::move(actor));
    ApplyLight(mLights.size() - 1);
    return true;
}

void EnvironmentRuntime::ApplyLight(size_t index)
{
    const auto& light = mSettings.lighting.localLights.at(index);
    auto& actor = mLights.at(index);
    actor->SetActorID(light.name);
    ApplyLocalLight(*actor, light, Light(index));
}

void EnvironmentRuntime::RemoveLight(size_t index)
{
    if (index >= mLights.size())
    {
        return;
    }
    mLights.erase(mLights.begin() + index);
    mSettings.lighting.localLights.erase(mSettings.lighting.localLights.begin() + index);
}

PointLightComponent* EnvironmentRuntime::Light(size_t index) const
{
    return mLights.at(index)->GetComponent<PointLightComponent>();
}

bool EnvironmentRuntime::Owns(const PointLightComponent* light) const
{
    return std::any_of(mLights.begin(), mLights.end(), [light](const auto& actor) {
        return actor.get() == light->GetOwner();
    });
}

} // namespace toy::kit
