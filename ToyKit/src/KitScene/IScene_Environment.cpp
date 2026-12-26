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
    settings.Validate();
    mEnvironment = std::make_unique<SceneEnvironment>(*mApp, &mPostEffect, mParticles, settings);
}

void IScene::SetAudio(SceneAudioDesc settings)
{
    if (mCodeAudio || !mAudioDocument.Path().empty())
        throw std::logic_error("Scene audio is already initialized");
    mAudio.Apply(mApp->GetAudioSystem(), std::move(settings));
    mCodeAudio = true;
}

bool IScene::ReloadAudio()
{
    if (mCodeAudio || !mAudioDocument.Reload()) return false;
    mAudio.Apply(mApp->GetAudioSystem(), mAudioDocument.Settings());
    return true;
}

bool IScene::SaveAudio(const SceneAudioDesc& settings)
{
    if (mCodeAudio || !mAudioDocument.Save(settings)) return false;
    mAudio.Apply(mApp->GetAudioSystem(), mAudioDocument.Settings());
    return true;
}

bool IScene::LoadEnvironment(const std::string& file)
{
    const auto path = DefinitionPaths(*mApp->GetAssetManager()).Resolve(file).string();
    if (mEnvironment)
    {
        return mEnvironment->Document().Path() == path && mEnvironment->Reload();
    }
    // 読み込みが成功してからシーンに登録する。失敗時は別のファイルで再試行できる。
    auto env = std::make_unique<SceneEnvironment>(*mApp, &mPostEffect, mParticles, GetSceneID());
    if (!env->Open(path))
    {
        toy::LogError("Failed to load environment %s", path.c_str());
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
    mEnvironment = std::make_unique<SceneEnvironment>(*mApp, &mPostEffect, mParticles, GetSceneID());
    return *mEnvironment;
}

} // namespace toy::kit
