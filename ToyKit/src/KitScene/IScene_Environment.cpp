#include "Utils/Log.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "KitScene/IScene.h"
#include "Engine/Core/Application.h"
#include "Asset/AssetManager.h"
#include <algorithm>
#include <stdexcept>

namespace toy::kit {

void IScene::UseSceneRendering(Actor& actor)
{
    auto* mesh = actor.GetComponent<MeshComponent>();
    if (!mesh)
    {
        return;
    }
    mMeshRendering.defaults.Apply(*mesh);
    // 環境が変わらないシーンでも、動的生成で配列を拡張する前に失効分を回収する。
    if (mRenderedObjects.size() == mRenderedObjects.capacity())
    {
        std::erase_if(mRenderedObjects, [](const ActorHandle& handle) { return !handle.Resolve(); });
    }
    mRenderedObjects.push_back(actor.GetHandle());
}

void IScene::BindMeshRendering()
{
    auto& runtime = mEnvironment->Runtime();
    runtime.mSyncMeshRendering = [this](const MeshRendering& rendering)
    {
        const auto& previous = mMeshRendering.defaults;
        if (previous != rendering.defaults)
        {
            for (const auto& handle : mRenderedObjects)
            {
                auto* actor = handle.Resolve();
                auto* mesh = actor ? actor->GetComponent<MeshComponent>() : nullptr;
                if (mesh)
                {
                    rendering.defaults.Apply(*mesh, &previous);
                }
            }
        }
        mCharacters.SetRendering(rendering);
        mMeshRendering = rendering;
    };
    runtime.mSyncMeshRendering(runtime.Settings().meshRendering);
}

void IScene::SetEnvironment(EnvironmentDesc settings)
{
    if (mEnvironment)
    {
        throw std::logic_error("Scene environment is already initialized");
    }
    settings.Validate();
    mEnvironment = std::make_unique<SceneEnvironment>(*mApp, &mPostEffect, mParticles, settings);
    BindMeshRendering();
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
    BindMeshRendering();
    return *mEnvironment;
}

} // namespace toy::kit
