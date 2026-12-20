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

namespace {
EnvironmentSettings::Fog ResolveFog(const EnvironmentDesc& d)
{
    return {d.fog.base, d.fog.distanceScale, d.sky == SkyType::Weather && d.fog.weatherEnabled};
}
} // namespace

float EnvironmentDesc::FogFactor(WeatherType type) const
{
    return ResolveFog(*this).weatherDistance ? WeatherFogFactor(type) : 1.f;
}

float EnvironmentDesc::FogFar(WeatherType type) const
{
    return EnvironmentFogFar(ResolveFog(*this), type);
}

WeatherType SceneEnvironment::CurrentWeather() const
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
    mPrevious.lighting.sun = lm->GetDirectionalLight();
    mPrevious.lighting.intensity = lm->GetSunIntensity();
    mPrevious.lighting.ambient = lm->GetAmbientColor();
    mPrevious.fog.base = lm->GetFogInfo();
    mPrevious.time.running = app.GetTimeOfDaySystem()->IsRunning();
    mPrevious.time.scale = app.GetTimeOfDaySystem()->GetTimeScale();
    if (mPath.empty())
    {
        // 初回表示では Apply せず、現在の空や時計をそのまま保つ。
        mSettings = mPrevious;
        mSettings.time.hour = app.GetTimeOfDaySystem()->GetHour();
        mSettings.time.minute = app.GetTimeOfDaySystem()->GetMinute();
        mSettings.sky = SkyType::None;
        mSettings.weather.overlay = false;
        if (mPreviousEnvironment)
        {
            const auto& e = *mPreviousEnvironment;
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
        clock->SetTime(d.time.hour, d.time.minute);
    }
    clock->SetTimeScale(d.time.scale);
    clock->SetRunning(d.time.running);
    EnvironmentSettings settings;
    settings.sky = d.sky;
    settings.space = d.space;
    settings.weather = {d.weather.type, d.weather.intensity, d.weather.overlay};
    settings.lighting = {d.ResolveAutomaticLighting() ? LightingMode::Automatic : LightingMode::Manual,
                         d.lighting.sun, d.lighting.ambient, d.lighting.intensity};
    settings.fog = ResolveFog(d);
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
    mSettings.lighting.pointLights.clear();
    for (const auto& l : mSaved.lighting.pointLights)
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
    mSettings.lighting.pointLights.push_back(light);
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
    mSettings.lighting.pointLights.erase(mSettings.lighting.pointLights.begin() + index);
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
        auto& entry = mSettings.lighting.pointLights[i];
        entry.name = mLights[i]->GetActorID();
        entry.enabled = l->IsEnabled();
        entry.data = {l->GetPosition(), l->GetColor(), l->GetIntensity(), l->GetConstant(),
                      l->GetLinear(), l->GetQuadratic(), l->GetRadius()};
    }
}

} // namespace toy::kit
