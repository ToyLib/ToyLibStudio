#include "Render/VK/VKSceneCaptureResources.h"
#include "Render/VK/VKDeviceContext.h"
#include "Render/VK/VKShaderTypes.h"
#include "Utils/Log.h"

namespace toy
{
bool VKSceneCaptureResources::Create(const VKDeviceContext& context, VkDescriptorPool pool,
                                     VkDescriptorSetLayout layout, uint32_t frames)
{
    Destroy();
    if (!context.Device() || !pool || !layout || !frames)
    {
        return false;
    }
    mDevice = context.Device();
    mPool = pool;
    for (auto& uniform : mUniform)
    {
        if (!uniform.Create(mDevice, context.PhysicalDevice(), pool, layout, sizeof(VKSceneUBO), frames))
        {
            toy::LogError("[VKSceneCaptureResources] Uniform creation failed");
            Destroy();
            return false;
        }
    }
    return true;
}

void VKSceneCaptureResources::Destroy()
{
    if (mDevice)
    {
        for (auto& uniform : mUniform)
        {
            uniform.Destroy(mDevice, mPool);
        }
    }
    mDevice = VK_NULL_HANDLE;
    mPool = VK_NULL_HANDLE;
    mNext = 0;
    mActive = Capacity;
}

void VKSceneCaptureResources::Upload(uint32_t frame, const VKSceneUBO& ubo)
{
    if (Active())
    {
        mUniform[mActive].Upload(mDevice, frame, &ubo, sizeof(ubo));
    }
}
} // namespace toy
