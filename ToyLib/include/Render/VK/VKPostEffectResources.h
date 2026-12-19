#pragma once
#include <vulkan/vulkan.h>
#include <memory>
#include <string>

namespace toy
{
class VKSceneRenderTarget;
class VKPostMidTarget;
class VKPipelineLibrary;

// 後処理の入力となるシーン画像と、2 段のエフェクトをつなぐ中間画像を管理する。
class VKPostEffectResources
{
public:
    VKPostEffectResources();
    ~VKPostEffectResources();
    VKPostEffectResources(const VKPostEffectResources&) = delete;
    VKPostEffectResources& operator=(const VKPostEffectResources&) = delete;

    bool Prepare(VkDevice device, VkExtent2D extent, VkFormat color, bool twoStages,
                 VKPipelineLibrary& pipelines, const std::string& shaderPath);
    void Destroy();
    VKSceneRenderTarget* Scene() const { return mScene.get(); }
    VKPostMidTarget* Mid() const { return mMid.get(); }

private:
    std::unique_ptr<VKSceneRenderTarget> mScene;
    std::unique_ptr<VKPostMidTarget> mMid;
};
}
