#include "KitScene/SceneEnvironment.h"
#include "Engine/Core/Application.h"
#include <utility>

namespace toy::kit {

SceneEnvironment::SceneEnvironment(Application& app, ScenePostEffect* postEffect,
                                   std::shared_ptr<const ParticleCatalog> catalog, const std::string& sceneID)
    : mRuntime(app, postEffect)
    , mPresets(EnvironmentDocument(*app.GetAssetManager(), sceneID, mRuntime.Settings()), std::move(catalog))
{
}

SceneEnvironment::SceneEnvironment(Application& app, ScenePostEffect* postEffect,
                                   std::shared_ptr<const ParticleCatalog> catalog, const EnvironmentDesc& settings)
    : mRuntime(app, postEffect)
    , mPresets(EnvironmentDocument(*app.GetAssetManager(), {}, settings), std::move(catalog))
    , mCodeDefined(true)
{
    Reset();
}

SceneEnvironment::SceneEnvironment(Application& app, ScenePostEffect* postEffect,
                                   std::shared_ptr<const ParticleCatalog> catalog, EnvironmentDocument document)
    : mRuntime(app, postEffect)
    , mPresets(std::move(document), std::move(catalog))
{
    Reset();
}

void SceneEnvironment::InstallPresets(const std::vector<EnvironmentDocument>& documents)
{
    for (const auto& document : documents) mPresets.Store(document);
}

void SceneEnvironment::Reset()
{
    mRuntime.SetSettings(mPresets.Current());
}

void SceneEnvironment::ReloadParticles()
{
    mRuntime.SetParticles(mPresets.RefreshParticles(mRuntime.Settings()));
}

bool SceneEnvironment::Open(const std::string& path)
{
    if (mCodeDefined || !mPresets.Open(path)) return false;
    Reset();
    return true;
}

bool SceneEnvironment::Reload()
{
    if (mCodeDefined || !mPresets.Reload()) return false;
    Reset();
    return true;
}

bool SceneEnvironment::SwitchPreset(const std::string& id)
{
    if (!Document().SupportsPresets() || id.empty()) return false;
    if (id == Document().PresetID()) return true;
    if (!mPresets.Select(id)) return false;
    Reset();
    return true;
}

bool SceneEnvironment::OpenPresetForEditing(const std::string& id)
{
    if (!Document().SupportsPresets() || id.empty()) return false;
    if (id == Document().PresetID()) return true;
    if (!mPresets.OpenForEditing(id)) return false;
    Reset();
    return true;
}

} // namespace toy::kit
