#include "Graphics/Effect/VKParticleBackend.h"
#include "ParticleInitial.h"
#include "ParticleCPU.h"
#include "Render/VK/VKRenderer.h"
#include "Render/VK/Pipeline/VKPipelinePresets.h"
#include "Render/VK/VKPushConstants.h"
#include "Render/RenderItem.h"
#include "Utils/Log.h"

namespace toy {
VKParticleBackend::VKParticleBackend(Actor* owner) : IParticleBackend(owner) {}

VKParticleBackend::~VKParticleBackend()
{
    auto& renderer = *static_cast<VKRenderer*>(GetOwner()->GetApp()->GetRenderer());
    mBuffers.Release(renderer, std::move(mUpdatePipeline));
}

void VKParticleBackend::Initialize(const ParticleDesc& desc)
{
    auto& renderer = *static_cast<VKRenderer*>(GetOwner()->GetApp()->GetRenderer());
    auto initial = particle::Initial<VKParticleGPU>(desc, *GetOwner(), desc.emission.warmStart);
    mBuffers.Reset(renderer, std::as_bytes(std::span{initial}));
    mDesc = desc;
    if (!mUpdatePipeline)
    {
        CreateUpdatePipeline();
    }
    // 更新パイプラインが使えない場合だけ、CPU 更新用に初期粒子を保持する。
    if (!mUpdatePipeline)
    {
        mFallback = std::move(initial);
    }
    else
    {
        mFallback.clear();
    }
}

void VKParticleBackend::Update(const ParticleFrameParams& frame)
{
    if (!mBuffers.Current())
    {
        return;
    }
    auto& renderer = *static_cast<VKRenderer*>(GetOwner()->GetApp()->GetRenderer());
    if (mUpdatePipeline)
    {
        QueueParticleUpdate(renderer, frame);
    }
    else
    {
        particle::StepCPU(std::span{mFallback}, mDesc, frame);
        mBuffers.UploadCPU(renderer, std::as_bytes(std::span{mFallback}));
    }
}

bool VKParticleBackend::BindGeometry(RenderItem& item)
{
    if (!mBuffers.Current())
    {
        return false;
    }
    item.geometry = GetOwner()->GetApp()->GetRenderer()->GetSpriteQuadHandle();
    item.gpuInstanceVB = reinterpret_cast<uint64_t>(mBuffers.Current());
    item.cull = CullMode::None;
    return true;
}

const char* VKParticleBackend::Name() const
{
    if (!mBuffers.Current())
    {
        return "VK (not initialized)";
    }
    return mUpdatePipeline ? "VK Compute" : "VK CPU fallback";
}

size_t VKParticleBackend::BufferBytes() const
{
    return mBuffers.Current() ? 2 * sizeof(VKParticleGPU) * mDesc.emission.capacity : 0;
}

bool VKParticleBackend::CreateUpdatePipeline()
{
    auto* app = GetOwner() ? GetOwner()->GetApp() : nullptr;
    if (!app)
    {
        return false;
    }
    
    auto* renderer = app->GetRenderer();
    auto* backend = static_cast<VKRenderer*>(renderer);
    if (!backend)
    {
        return false;
    }
    
    VkDevice device = backend->GetVKDevice();
    if (device == VK_NULL_HANDLE)
    {
        return false;
    }
    
    const std::string base = backend->GetShaderPath() + "VK/spv/";
    
    mUpdatePipeline.reset();
    
    VKComputePipelineDesc desc =
    toy::VKPipelinePresets::MakeParticleUpdateCompute(base);
    
    mUpdatePipeline = std::make_unique<VKComputePipeline>();
    if (!mUpdatePipeline->Create(device, desc))
    {
        toy::LogError("[VKParticleBackend] CreateUpdatePipeline failed");
        mUpdatePipeline.reset();
        return false;
    }
    
    return true;
}

void VKParticleBackend::QueueParticleUpdate(VKRenderer& renderer, const ParticleFrameParams& frame)
{
    const float lifeMax = std::max(0.01f, mDesc.particle.lifetime);

    const auto emitterPos = frame.origin;

    const auto fieldCenter = emitterPos;
    VKParticleUpdatePC pc{};
    pc.deltaTime = frame.deltaTime;
    pc.time      = frame.elapsed;
    pc.lifeMax   = lifeMax;
    pc.mode      = static_cast<int>(mDesc.mode);

    pc.emitterPos[0] = emitterPos.x;
    pc.emitterPos[1] = emitterPos.y;
    pc.emitterPos[2] = emitterPos.z;
    pc.emitterPos[3] = 0.0f;

    pc.misc0[0] = mDesc.motion.gravity;
    pc.misc0[1] = mDesc.motion.lift;
    pc.misc0[2] = mDesc.motion.spread;
    pc.misc0[3] = mDesc.emission.rate;

    pc.misc1[0] = mDesc.emission.ramp;
    pc.misc1[1] = static_cast<float>(mDesc.emission.capacity);
    pc.misc1[2] = mDesc.field.respawnTop ? 1.0f : 0.0f;
    pc.misc1[3] = frame.emitting ? 1.f : 0.f;

    pc.fieldCenter[0] = fieldCenter.x;
    pc.fieldCenter[1] = fieldCenter.y;
    pc.fieldCenter[2] = fieldCenter.z;
    pc.fieldCenter[3] = 0.0f;

    pc.fieldExtent[0] = mDesc.field.extent.x;
    pc.fieldExtent[1] = mDesc.field.extent.y;
    pc.fieldExtent[2] = mDesc.field.extent.z;
    pc.fieldExtent[3] = 0.0f;

    pc.wind[0] = mDesc.motion.wind.x;
    pc.wind[1] = mDesc.motion.wind.y;
    pc.wind[2] = mDesc.motion.wind.z;
    pc.wind[3] = 0.0f;

    constexpr uint32_t kLocalSizeX = VKPipelinePresets::ParticleGroupSize;
    const uint32_t groups = (mDesc.emission.capacity + kLocalSizeX - 1) / kLocalSizeX;

    mBuffers.Dispatch(renderer.ComputeQueue(), *mUpdatePipeline, pc, groups);
}
} // namespace toy
