#include "VKPointCompute.h"
#include "Render/VK/VKUtil.h"
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace toy {
namespace {
constexpr uint32_t GroupSize = 64;
struct Step
{
    float deltaTime;
    uint32_t count;
};
static_assert(sizeof(Step) == 8);
}

VKPointCompute::VKPointCompute(VKRenderer& renderer, const std::filesystem::path& shader)
    : mRenderer(renderer), mPipeline(std::make_unique<VKComputePipeline>())
{
    if (!mPipeline->CreateStorage(renderer.GetVKDevice(), shader.string(), 2, sizeof(Step), GroupSize))
    {
        throw std::runtime_error("Cannot create point compute pipeline: " + shader.string());
    }
}

VKPointCompute::~VKPointCompute()
{
    mBuffers.Release(mRenderer, std::move(mPipeline));
}

void VKPointCompute::Reset(std::span<const CloudPoint> initial)
{
    const auto gpu = mRenderer.GetVKPhysicalDevice();
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(gpu, &props);
    if (initial.size_bytes() > props.limits.maxStorageBufferRange ||
        initial.size() > uint64_t(GroupSize) * props.limits.maxComputeWorkGroupCount[0])
    {
        throw std::length_error("Point count exceeds Vulkan storage or dispatch limits");
    }

    mCount = 0;
    mBuffers.Reset(mRenderer, std::as_bytes(initial));
    mCount = static_cast<uint32_t>(initial.size());
}

void VKPointCompute::Dispatch(float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime < 0)
    {
        throw std::invalid_argument("Expected a finite, nonnegative time step");
    }
    if (!mCount || deltaTime == 0)
    {
        return;
    }

    mBuffers.Dispatch(mRenderer.ComputeQueue(), *mPipeline, Step{deltaTime, mCount},
                      (mCount + GroupSize - 1) / GroupSize);
}
} // namespace toy
