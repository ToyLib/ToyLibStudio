#include "KitScene/SceneEnvironment.h"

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

void SceneEnvironment::ReloadParticles()
{
    mRuntime.SetParticles(mPresets.RefreshParticles(mRuntime.Settings()));
}

bool SceneEnvironment::SwitchPreset(const std::string& id)
{
    if (mCodeDefined || id.empty()) return false;
    if (id == PresetID()) return true;
    if (!mPresets.Select(id)) return false;
    Reset();
    return true;
}

} // namespace toy::kit
