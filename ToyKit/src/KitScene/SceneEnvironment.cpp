#include "KitScene/SceneEnvironment.h"
#include "Engine/Core/Application.h"
#include "KitParticle/ParticleJson.h"
#include "Utils/Log.h"

namespace toy::kit {

SceneEnvironment::SceneEnvironment(Application& app, ScenePostEffect* postEffect, const std::string& sceneID)
    : mAssets(*app.GetAssetManager()), mRuntime(app, postEffect), mDocument(mAssets, sceneID, mRuntime.Settings())
{
}

SceneEnvironment::SceneEnvironment(Application& app, ScenePostEffect* postEffect, const EnvironmentDesc& settings)
    : mAssets(*app.GetAssetManager()), mRuntime(app, postEffect), mDocument(mAssets, {}, settings), mCodeDefined(true)
{
    Reset();
}

namespace {
EnvironmentParticles ResolveParticles(const DefinitionPaths& paths, const EnvironmentDesc& desc)
{
    EnvironmentParticles result;
    for (const auto& ref : desc.particles)
    {
        if (!result.contains(ref.type)) result.emplace(ref.type, LoadParticle(paths, ref.type));
    }
    return result;
}
}

EnvironmentAsset ResolveEnvironment(const DefinitionPaths& paths, const EnvironmentDesc& desc)
{
    desc.Validate();
    return {desc, ResolveParticles(paths, desc)};
}

void SceneEnvironment::Reset()
{
    mRuntime.SetSettings(ResolveEnvironment(DefinitionPaths(mAssets), mDocument.Settings()));
}

void SceneEnvironment::ReloadParticles()
{
    mRuntime.SetParticles(ResolveParticles(DefinitionPaths(mAssets), mRuntime.Settings()));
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

void SceneEnvironment::PreparePresets(const std::vector<std::string>& ids, const EnvironmentParticles& catalog)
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
        Preset preset{document.mCurrent, {}};
        for (const auto& ref : preset.document.settings.particles)
        {
            if (auto it = catalog.find(ref.type); it != catalog.end())
                preset.particles.try_emplace(ref.type, it->second);
            else
                LogError("Environment %s: missing particle %s", id.c_str(), ref.type.c_str());
        }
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
