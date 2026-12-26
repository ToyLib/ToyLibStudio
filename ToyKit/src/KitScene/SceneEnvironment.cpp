#include "KitScene/SceneEnvironment.h"
#include "Engine/Core/Application.h"

namespace toy::kit {

SceneEnvironment::SceneEnvironment(Application& app, ScenePostEffect* postEffect, const std::string& sceneID)
    : mRuntime(app, postEffect), mDocument(*app.GetAssetManager(), sceneID, mRuntime.Settings())
{
}

SceneEnvironment::SceneEnvironment(Application& app, ScenePostEffect* postEffect, const EnvironmentDesc& settings)
    : mRuntime(app, postEffect), mDocument(*app.GetAssetManager(), {}, settings), mCodeDefined(true)
{
    Reset();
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
