#include "KitScene/SceneEnvironment.h"
#include "Engine/Core/Application.h"
#include <stdexcept>
#include "Utils/Log.h"

namespace toy::kit {

SceneEnvironment::SceneEnvironment(Application& app, ScenePostEffect* postEffect,
                                   std::shared_ptr<const ParticleCatalog> catalog, const std::string& sceneID)
    : mCatalog(std::move(catalog)), mRuntime(app, postEffect), mDocument(*app.GetAssetManager(), sceneID, mRuntime.Settings())
{
    if (!mCatalog) throw std::invalid_argument("Missing particle catalog");
}

SceneEnvironment::SceneEnvironment(Application& app, ScenePostEffect* postEffect,
                                   std::shared_ptr<const ParticleCatalog> catalog, const EnvironmentDesc& settings)
    : mCatalog(std::move(catalog)), mRuntime(app, postEffect), mDocument(*app.GetAssetManager(), {}, settings), mCodeDefined(true)
{
    if (!mCatalog) throw std::invalid_argument("Missing particle catalog");
    Reset();
}

namespace {
ParticleCatalog ResolveParticles(const ParticleCatalog& catalog, const EnvironmentDesc& desc)
{
    ParticleCatalog result;
    for (const auto& ref : desc.particles)
    {
        if (result.contains(ref.type)) continue;
        if (auto it = catalog.find(ref.type); it != catalog.end())
            result.emplace(*it);
        else
            LogError("Environment: missing particle %s", ref.type.c_str());
    }
    return result;
}
}

EnvironmentAsset ResolveEnvironment(const ParticleCatalog& catalog, const EnvironmentDesc& desc)
{
    desc.Validate();
    return {desc, ResolveParticles(catalog, desc)};
}

void SceneEnvironment::Reset()
{
    mRuntime.SetSettings(ResolveEnvironment(*mCatalog, mDocument.Settings()));
}

void SceneEnvironment::ReloadParticles()
{
    mRuntime.SetParticles(ResolveParticles(*mCatalog, mRuntime.Settings()));
    for (auto& [id, preset] : mPresets)
        preset.particles = ResolveParticles(*mCatalog, preset.document.settings);
}

bool SceneEnvironment::Open(const std::string& path)
{
    if (mCodeDefined || !mDocument.Open(path)) return false;
    Reset();
    return true;
}

bool SceneEnvironment::Reload()
{
    if (mCodeDefined || !mDocument.Reload()) return false;
    Reset();
    return true;
}

void SceneEnvironment::PreparePresets(const std::vector<std::string>& ids)
{
    mPresets.clear();
    auto document = mDocument;
    for (const auto& id : ids)
    {
        if (id != "Default" && !document.LoadNamedPreset(id))
        {
            LogError("Cannot load environment preset %s", id.c_str());
            continue;
        }
        Preset preset{document.mCurrent, ResolveParticles(*mCatalog, document.Settings())};
        mPresets.emplace(id, std::move(preset));
    }
}

bool SceneEnvironment::SwitchPreset(const std::string& id)
{
    if (!mDocument.SupportsPresets()) return false;
    if (id == mDocument.PresetID()) return true;
    const auto it = mPresets.find(id);
    if (it == mPresets.end()) return false;
    const auto& preset = it->second;
    mRuntime.SetSettings({preset.document.settings, preset.particles});
    mDocument.mCurrent = preset.document;
    mDocument.mPresetID = id;
    return true;
}

bool SceneEnvironment::OpenPresetForEditing(const std::string& id)
{
    if (!mDocument.SupportsPresets()) return false;
    if (id == mDocument.PresetID()) return true;
    if (!mDocument.OpenPresetForEditing(id)) return false;
    Reset();
    return true;
}

} // namespace toy::kit
