#include "KitScene/SceneEnvironment.h"
#include "KitScene/SceneLayoutDesc.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "Environment/EnvironmentSystem.h"
#include "Engine/Core/Application.h"
#include "Engine/Core/Actor.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Render/IRenderer.h"
#include <algorithm>

namespace toy::kit {

float EnvironmentDesc::FogFar(WeatherType type) const
{
    return EnvironmentFogFar({fog, fogDistanceScale, sky == SkyType::Weather && weatherFogEnabled}, type);
}

WeatherType SceneEnvironment::CurrentWeather() const
{
    return mApp.GetEnvironmentSystem()->Settings().weather.type;
}

namespace {
void ApplyLighting(LightingManager& lm, const EnvironmentDesc& d)
{
    lm.SetAmbientColor(d.ambient);
    lm.SetDirectionalLight(d.sun);
    lm.SetSunIntensity(d.intensity);
    FogInfo fog = d.fog;
    fog.MaxDist = d.FogFar(d.weather);
    lm.SetFogInfo(fog);
}
} // namespace

SceneEnvironment::SceneEnvironment(Application& app, std::string path,
                                   const std::string& sceneID)
    : mApp(app), mSceneID(SceneDirectory(sceneID).empty() ? "" : sceneID),
      mDefaultPath(path), mPath(std::move(path))
{
    auto lm = app.GetRenderer()->GetLightingManager();
    auto* system = app.GetEnvironmentSystem();
    if (system->Active())
    {
        mPreviousEnvironment = system->Settings();
    }
    mPreviousClock = *app.GetTimeOfDaySystem();
    mPrevious.sun = lm->GetDirectionalLight();
    mPrevious.intensity = lm->GetSunIntensity();
    mPrevious.ambient = lm->GetAmbientColor();
    mPrevious.fog = lm->GetFogInfo();
    mPrevious.running = app.GetTimeOfDaySystem()->IsRunning();
    mPrevious.timeScale = app.GetTimeOfDaySystem()->GetTimeScale();
    if (mPath.empty())
    {
        // 初回表示では Apply せず、現在の空や時計をそのまま保つ。
        mSettings = mPrevious;
        mSettings.hour = app.GetTimeOfDaySystem()->GetHour();
        mSettings.minute = app.GetTimeOfDaySystem()->GetMinute();
        mSettings.sky = SkyType::None;
        mSettings.overlay = false;
        mSettings.automaticLighting = false;
        if (mPreviousEnvironment)
        {
            const auto& e = *mPreviousEnvironment;
            mSettings.sky = e.sky;
            mSettings.space = e.space;
            mSettings.automaticLighting = e.lighting.mode == LightingMode::Automatic;
            mSettings.weatherIntensity = e.weather.intensity;
            mSettings.overlay = e.weather.overlay;
            mSettings.weather = e.weather.type;
            mSettings.sun = e.lighting.sun;
            mSettings.intensity = e.lighting.intensity;
            mSettings.ambient = e.lighting.ambient;
            mSettings.fog = e.fog.base;
            mSettings.fogDistanceScale = e.fog.distanceScale;
            mSettings.weatherFogEnabled = e.fog.weatherDistance;
        }
        mSaved = mSettings;
        mInitial = mSettings;
    }
}

SceneEnvironment::~SceneEnvironment()
{
    if (!mApp.GetRenderer())
    {
        return;
    }
    auto* clock = mApp.GetTimeOfDaySystem();
    if (mSettings.restoreTime)
    {
        *clock = mPreviousClock;
    }
    else
    {
        clock->SetRunning(mPrevious.running);
        clock->SetTimeScale(mPrevious.timeScale);
    }
    auto* system = mApp.GetEnvironmentSystem();
    if (mPreviousEnvironment)
    {
        system->Configure(*mPreviousEnvironment);
    }
    else
    {
        system->Clear();
        ApplyLighting(*mApp.GetRenderer()->GetLightingManager(), mPrevious);
    }
}

void SceneEnvironment::Apply(bool setClock)
{
    const auto& d = mSettings;
    auto* clock = mApp.GetTimeOfDaySystem();
    if (setClock)
    {
        clock->SetTime(d.hour, d.minute);
    }
    clock->SetTimeScale(d.timeScale);
    clock->SetRunning(d.running);
    EnvironmentSettings settings;
    settings.sky = d.sky;
    settings.space = d.space;
    settings.weather = {d.weather, d.weatherIntensity, d.overlay};
    settings.lighting = {d.automaticLighting ? LightingMode::Automatic : LightingMode::Manual,
                         d.sun, d.ambient, d.intensity};
    settings.fog = {d.fog, d.fogDistanceScale, d.sky == SkyType::Weather && d.weatherFogEnabled};
    mApp.GetEnvironmentSystem()->Configure(settings);
}

void SceneEnvironment::RestartParticles()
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
        if (!LoadParticle(mApp, ref.type).Attach(*actor, ref, reuse) && reuse)
        {
            actor->RemoveComponent(reuse);
        }
    }
}

void SceneEnvironment::UpdateParticles(float deltaTime, const std::string& type)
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

void SceneEnvironment::Update(float deltaTime)
{
    UpdateParticles(deltaTime);
}

void SceneEnvironment::Reset()
{
    mLights.clear();
    mSettings = mSaved;
    RestartParticles();
    mSettings.pointLights.clear();
    for (const auto& l : mSaved.pointLights)
    {
        AddLight(l);
    }
    Apply(true);
    Update(0);
}


bool SceneEnvironment::AddLight(const EnvironmentLight& light)
{
    if (mLights.size() >= kMaxScenePointLights)
    {
        return false;
    }
    // 固定光源は更新不要。シーンが直接所有し、削除時に照明リストから即座に外す。
    auto actor = std::make_unique<Actor>(&mApp);
    actor->SetActorID(light.name);
    const auto& p = light.data;
    actor->SetPosition(p.position);
    auto* l = actor->CreateComponent<PointLightComponent>();
    l->SetEnabled(light.enabled);
    l->SetColor(p.color);
    l->SetIntensity(p.intensity);
    l->SetRadius(p.radius);
    l->SetConstant(p.constant);
    l->SetLinear(p.linear);
    l->SetQuadratic(p.quadratic);
    mSettings.pointLights.push_back(light);
    mLights.push_back(std::move(actor));
    return true;
}

void SceneEnvironment::RemoveLight(size_t index)
{
    if (index >= mLights.size())
    {
        return;
    }
    mLights.erase(mLights.begin() + index);
    mSettings.pointLights.erase(mSettings.pointLights.begin() + index);
}

PointLightComponent* SceneEnvironment::Light(size_t index) const
{
    return mLights.at(index)->GetComponent<PointLightComponent>();
}

bool SceneEnvironment::Owns(const PointLightComponent* light) const
{
    return std::any_of(mLights.begin(), mLights.end(), [light](const auto& actor) {
        return actor.get() == light->GetOwner();
    });
}

void SceneEnvironment::SyncLights()
{
    for (size_t i = 0; i < mLights.size(); ++i)
    {
        const auto* l = Light(i);
        auto& entry = mSettings.pointLights[i];
        entry.name = mLights[i]->GetActorID();
        entry.enabled = l->IsEnabled();
        entry.data = {l->GetPosition(), l->GetColor(), l->GetIntensity(), l->GetConstant(),
                      l->GetLinear(), l->GetQuadratic(), l->GetRadius()};
    }
}

} // namespace toy::kit
