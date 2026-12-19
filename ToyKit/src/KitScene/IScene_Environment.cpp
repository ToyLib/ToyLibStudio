#include "Utils/Log.h"
#include "KitScene/IScene.h"
#include "Engine/Core/Application.h"
#include "Asset/AssetManager.h"

namespace toy::kit {

bool IScene::LoadEnvironment(const std::string& file)
{
    const auto path = (mApp->GetAssetManager()->ResolveLogicalPath(file)).string();
    if (mEnvironment)
    {
        return mEnvironment->Path() == path && mEnvironment->Reload();
    }
    auto env = std::make_unique<SceneEnvironment>(*mApp, path, GetSceneID());
    if (!env->Reload())
    {
        toy::LogError("Failed to load environment %s", env->Path().c_str());
        return false;
    }
    mEnvironment = std::move(env);
    return true;
}

SceneEnvironment& IScene::EnsureEnvironment()
{
    if (mEnvironment)
    {
        return *mEnvironment;
    }
    mEnvironment = std::make_unique<SceneEnvironment>(*mApp, "", GetSceneID());
    return *mEnvironment;
}

} // namespace toy::kit
