#include "KitCore/DefinitionPaths.h"
#include "Utils/Log.h"
#include "KitScene/IScene.h"
#include "Engine/Core/Application.h"
#include "Asset/AssetManager.h"
#include <stdexcept>

namespace toy::kit {

void IScene::SetEnvironment(EnvironmentDesc settings)
{
    if (mEnvironment)
    {
        throw std::logic_error("Scene environment is already initialized");
    }
    auto environment = std::make_unique<SceneEnvironment>(*mApp, "");
    environment->mPostEffect = &mPostEffect;
    environment->InitFromCode(std::move(settings));
    mEnvironment = std::move(environment);
}

void IScene::SetAudio(SceneAudioDesc settings)
{
    mAudio.InitFromCode(mApp->GetAudioSystem(), std::move(settings));
}

bool IScene::LoadEnvironment(const std::string& file)
{
    const auto path = DefinitionPaths::ResolveMounted(*mApp->GetAssetManager(), file).string();
    if (mEnvironment)
    {
        return mEnvironment->Path() == path && mEnvironment->Reload();
    }
    // 読み込みが成功してからシーンに登録する。失敗時は別のファイルで再試行できる。
    auto env = std::make_unique<SceneEnvironment>(*mApp, path, GetSceneID());
    env->mPostEffect = &mPostEffect;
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
    // 環境ファイルのないシーンでも、最初に編集した時点の時計と照明を復元できるようにする。
    mEnvironment = std::make_unique<SceneEnvironment>(*mApp, "", GetSceneID());
    mEnvironment->mPostEffect = &mPostEffect;
    return *mEnvironment;
}

} // namespace toy::kit
