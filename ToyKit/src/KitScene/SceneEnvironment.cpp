#include "KitScene/SceneEnvironment.h"
#include "Engine/Core/Application.h"
#include "KitParticle/ParticleJson.h"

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

bool SceneEnvironment::SwitchPreset(const std::string& id)
{
    if (!mDocument.SupportsPresets()) return false;
    if (id == mDocument.PresetID()) return true;
    if (!mDocument.SwitchPreset(id)) return false;
    Reset();
    return true;
}

} // namespace toy::kit
