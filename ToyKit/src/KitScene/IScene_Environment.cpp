#include "Utils/Log.h"
#include "KitScene/IScene.h"
#include "Engine/Core/Application.h"
#include "Asset/AssetManager.h"
#include <stdexcept>

namespace toy::kit {

void IScene::BindCharacterRendering()
{
    auto& runtime = mEnvironment->Runtime();
    runtime.mSyncCharacterRendering = [this](const CharacterRendering& rendering)
    {
        mCharacters.SetRendering(rendering);
    };
    mCharacters.SetRendering(runtime.Settings().characterRendering);
}

void IScene::SetEnvironment(EnvironmentDesc settings)
{
    if (mEnvironment)
    {
        throw std::logic_error("Scene environment is already initialized");
    }
    settings.Validate();
    mEnvironment = std::make_unique<SceneEnvironment>(*mApp, &mPostEffect, mParticles, settings);
    BindCharacterRendering();
}

void IScene::SetAudio(SceneAudioDesc settings)
{
    if (mCodeAudio || !mEditing.Audio().Path().empty())
    {
        throw std::logic_error("Scene audio is already initialized");
    }
    mAudio.Apply(mApp->GetAudioSystem(), std::move(settings));
    mCodeAudio = true;
}

SceneEnvironment& IScene::EnsureEnvironment()
{
    if (mEnvironment)
    {
        return *mEnvironment;
    }
    // 環境ファイルのないシーンでも、最初に編集した時点の時計と照明を復元できるようにする。
    mEnvironment = std::make_unique<SceneEnvironment>(*mApp, &mPostEffect, mParticles);
    BindCharacterRendering();
    return *mEnvironment;
}

} // namespace toy::kit
