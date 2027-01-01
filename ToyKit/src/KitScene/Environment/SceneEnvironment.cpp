#include "KitScene/Environment/SceneEnvironment.h"
#include <cmath>

namespace toy::kit {

SceneEnvironment::SceneEnvironment(Application& app, ScenePostEffect* postEffect,
                                   std::shared_ptr<const ParticleCatalog> catalog)
    : mRuntime(app, postEffect), mPresets(mRuntime.Settings(), std::move(catalog))
{
}

SceneEnvironment::SceneEnvironment(Application& app, ScenePostEffect* postEffect,
                                   std::shared_ptr<const ParticleCatalog> catalog, const EnvironmentDesc& settings)
    : mRuntime(app, postEffect), mPresets(settings, std::move(catalog)), mCodeDefined(true)
{
    Reset();
}

void SceneEnvironment::Reset()
{
    mRuntime.SetSettings(mPresets.Current());
}

void SceneEnvironment::ReplaceParticleCatalog(std::shared_ptr<const ParticleCatalog> catalog)
{
    mPresets.ReplaceParticleCatalog(std::move(catalog));
    ApplyParticleSettings();
}

void SceneEnvironment::ApplyParticleSettings()
{
    mRuntime.SetParticles(mPresets.ParticlesFor(mRuntime.Settings()));
}

bool SceneEnvironment::SwitchPreset(const std::string& id, float duration)
{
    if (mCodeDefined || id.empty() || !std::isfinite(duration) || duration < 0.f)
    {
        return false;
    }
    if (id == PresetID())
    {
        return true;
    }
    if (!mPresets.Select(id))
    {
        return false;
    }
    mRuntime.SetSettings(mPresets.Current(), duration);
    return true;
}

} // namespace toy::kit
