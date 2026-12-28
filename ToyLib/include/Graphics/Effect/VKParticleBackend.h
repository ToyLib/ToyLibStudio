#pragma once

#include "Graphics/Effect/IParticleBackend.h"
#include "Render/VK/Pipeline/VKComputePipeline.h"

#include "Render/VK/VKShaderTypes.h"
#include <vulkan/vulkan.h>
#include <memory>
#include "Graphics/Effect/VKSimulationBuffers.h"
#include <vector>

namespace toy
{

class VisualComponent;
class RenderQueue;

// Vulkan のコンピュートシェーダーで粒子の状態を更新し、描画用のバッファを管理する。
class VKParticleBackend : public IParticleBackend
{
public:
    explicit VKParticleBackend(class Actor* owner);
    ~VKParticleBackend() override;

    void Initialize(const ParticleDesc& desc) override;

    void Update(const ParticleFrameParams& frame) override;

    bool BindGeometry(RenderItem& item) override;
    const char* Name() const override;
    size_t BufferBytes() const override;

private:
    void QueueParticleUpdate(class VKRenderer& renderer, const ParticleFrameParams& frame);
    bool CreateUpdatePipeline();
    ParticleDesc mDesc{};
    VKSimulationBuffers mBuffers;
    std::vector<VKParticleGPU> mFallback;
    std::unique_ptr<VKComputePipeline> mUpdatePipeline;
};
} // namespace toy
