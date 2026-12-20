#include "Graphics/Effect/ComputeProgramComponent.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Render/VK/VKRenderer.h"
#include "Render/VK/VKUtil.h"
#include "Render/VK/Pipeline/VKComputePipeline.h"
#include "Asset/Material/Texture.h"
#include "Render/VK/VKTextureGPU.h"
#include <cstring>
#include <stdexcept>

namespace toy {
namespace {
// GPU の計算出力を点の個数とインスタンスバッファの組として描画側へ渡す。
struct Stream final : PointStream
{
    uint32_t count{};
    VkBuffer buffer{};
    uint32_t Count() const override { return count; }
    uint64_t InstanceBuffer() const override { return reinterpret_cast<uint64_t>(buffer); }
};

void CopyMapped(VkDevice device, VkDeviceMemory memory, std::size_t size,
                const void* source, void* destination)
{
    void* mapped{};
    if (vkMapMemory(device, memory, 0, size, 0, &mapped) != VK_SUCCESS)
    {
        throw std::runtime_error("Cannot map compute storage");
    }
    if (source)
    {
        std::memcpy(mapped, source, size);
    }
    else
    {
        std::memcpy(destination, mapped, size);
    }
    vkUnmapMemory(device, memory);
}
}

struct ComputeProgramComponent::Impl
{
    VKRenderer& renderer;
    std::unique_ptr<VKComputePipeline> pipeline = std::make_unique<VKComputePipeline>();
    bool Ready() const { return outputs.size() == sizes.size(); }
    std::vector<VKRenderer::ComputeBuffer> buffers;
    std::vector<VKComputeOutput> outputs;
    std::vector<std::shared_ptr<Stream>> streams;
    std::vector<VkDeviceSize> sizes;
    uint32_t constantBytes;
    VkPhysicalDeviceLimits limits{};

    Impl(VKRenderer& r, uint32_t count, uint32_t bytes)
        : renderer(r), sizes(count), constantBytes(bytes)
    {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(r.GetVKPhysicalDevice(), &props);
        limits = props.limits;
    }

    void Release(bool final)
    {
        renderer.ComputeQueue().Cancel(this);
        if (final || !buffers.empty())
        {
            renderer.RetireComputeResources(final ? std::move(pipeline) : nullptr,
                                            std::move(buffers));
        }
        buffers.clear();
        streams.clear();
        outputs.clear();
    }
    ~Impl() { Release(true); }
};

ComputeProgramComponent::ComputeProgramComponent(Actor* owner, const std::filesystem::path& shader,
                                                 uint32_t bindingCount, uint32_t constantBytes)
    : Component(owner)
{
    auto* renderer = dynamic_cast<VKRenderer*>(owner->GetApp()->GetRenderer());
    if (!renderer || !bindingCount || bindingCount > MaxComputeBindings || !constantBytes ||
        constantBytes > 128 || constantBytes % 4)
    {
        throw std::invalid_argument("Expected Vulkan, 1-4 storage buffers and 4-128 aligned constant bytes");
    }
    m = std::make_unique<Impl>(*renderer, bindingCount, constantBytes);
    if (!m->pipeline->CreateStorage(renderer->GetVKDevice(), shader.string(), bindingCount, constantBytes))
    {
        throw std::runtime_error("Cannot create compute pipeline: " + shader.string());
    }
}

ComputeProgramComponent::~ComputeProgramComponent() = default;

void ComputeProgramComponent::Reset(std::span<const ComputeStorage> bindings)
{
    if (bindings.size() != m->sizes.size())
    {
        throw std::invalid_argument("Compute binding count changed");
    }
    for (const auto& b : bindings)
    {
        if (b.data.empty() == (b.pointCount == 0) ||
            b.data.size() > m->limits.maxStorageBufferRange ||
            b.pointCount > m->limits.maxStorageBufferRange / sizeof(CloudPoint))
        {
            throw std::invalid_argument("Expected nonempty data or a point output within device limits");
        }
    }
    m->Release(false);
    const auto device = m->renderer.GetVKDevice();
    m->buffers.resize(bindings.size());
    m->streams.resize(bindings.size());
    for (unsigned i = 0; i < bindings.size(); ++i)
    {
        const auto& b = bindings[i];
        auto& slot = m->buffers[i];
        auto& size = m->sizes[i];
        size = b.pointCount ? sizeof(CloudPoint) * b.pointCount : b.data.size();
        VkBufferUsageFlags usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                   VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        if (b.pointCount)
        {
            usage |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        }
        if (!vkutil::CreateBuffer_HostVisible(m->renderer.GetVKPhysicalDevice(), device, size,
                                              usage, slot.buffer, slot.memory))
        {
            throw std::runtime_error("Cannot allocate compute storage");
        }
        VKComputeOutput output{slot.buffer, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                              VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT};
        if (b.pointCount)
        {
            auto view = std::make_shared<Stream>();
            view->buffer = slot.buffer;
            view->count = b.pointCount;
            m->streams[i] = std::move(view);
            output.nextStages |= VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT;
            output.nextAccess |= VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT;
        }
        else
        {
            CopyMapped(device, slot.memory, size, b.data.data(), nullptr);
        }
        m->outputs.push_back(output);
    }
}

std::weak_ptr<const PointStream> ComputeProgramComponent::Output(unsigned binding) const
{
    if (!m->streams.at(binding))
    {
        throw std::invalid_argument("Expected point output");
    }
    return m->streams[binding];
}

void ComputeProgramComponent::Dispatch(uint32_t groups, std::span<const std::byte> constants)
{
    if (!m->Ready() || constants.size() != m->constantBytes || groups > m->limits.maxComputeWorkGroupCount[0])
    {
        throw std::invalid_argument("Invalid compute dispatch");
    }
    if (!groups)
    {
        return;
    }
    m->renderer.ComputeQueue().Enqueue(m.get(), [state=m.get(), groups,
        data=std::vector<std::byte>(constants.begin(), constants.end())](VkCommandBuffer cmd) {
        VkDescriptorBufferInfo bindings[MaxComputeBindings]{};
        for (size_t i = 0; i < state->buffers.size(); ++i)
        {
            bindings[i] = {state->buffers[i].buffer, 0, state->sizes[i]};
        }
        RecordComputeDispatch(cmd, *state->pipeline, {bindings, state->buffers.size()},
                              data, {groups, 1, 1}, state->outputs);
    });
}

void ComputeProgramComponent::Update(unsigned binding, std::span<const std::byte> bytes)
{
    if (!m->Ready() || bytes.empty() || bytes.size()%4 || bytes.size()>m->sizes.at(binding))
    {
        throw std::invalid_argument("Expected aligned compute buffer data");
    }
    const auto buffer = m->buffers.at(binding).buffer;
    m->renderer.ComputeQueue().Enqueue(m.get(), [buffer,
        data=std::vector<std::byte>(bytes.begin(),bytes.end())](VkCommandBuffer cmd) {
        toy::vkutil::CmdMemoryBarrier(cmd,
            VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT,
            VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        // vkCmdUpdateBuffer accepts up to 64 KiB per command.
        constexpr size_t chunk = 65536;
        for (size_t offset=0; offset<data.size(); offset+=chunk)
        {
            vkCmdUpdateBuffer(cmd,buffer,offset,std::min(chunk,data.size()-offset),data.data()+offset);
        }
        toy::vkutil::CmdMemoryBarrier(cmd,
            VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT);
    });
}

void ComputeProgramComponent::CopyRGBA8(unsigned binding, const std::shared_ptr<Texture>& target)
{
    const auto* texture = target ? dynamic_cast<VKTextureGPU*>(target->GetGPU()) : nullptr;
    if (!m->Ready() || !texture || !texture->IsUploadTarget() ||
        VkDeviceSize(texture->GetWidth())*texture->GetHeight()*4 != m->sizes.at(binding))
    {
        throw std::invalid_argument("Expected matching RGBA8 texture");
    }
    const auto buffer = m->buffers.at(binding).buffer;
    const auto image = texture->GetImage();
    m->renderer.ComputeQueue().Enqueue(m.get(), [target,buffer,image](VkCommandBuffer cmd) {
        auto* gpu = dynamic_cast<VKTextureGPU*>(target->GetGPU());
        if (!gpu || gpu->GetImage()!=image)
        {
            return;
        }
        VkMemoryBarrier2 ready{};
        ready.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        ready.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
        ready.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        VkImageMemoryBarrier2 transition{};
        transition.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        transition.image = image;
        transition.srcQueueFamilyIndex = transition.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        transition.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        transition.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        transition.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        transition.srcAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
        transition.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        {
            VkDependencyInfo dependency{};
            dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
            ready.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
            ready.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            dependency.memoryBarrierCount = 1;
            dependency.pMemoryBarriers = &ready;
            transition.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
            transition.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            dependency.imageMemoryBarrierCount = 1;
            dependency.pImageMemoryBarriers = &transition;
            vkCmdPipelineBarrier2(cmd, &dependency);
        }
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        region.imageExtent = {uint32_t(gpu->GetWidth()),uint32_t(gpu->GetHeight()),1};
        vkCmdCopyBufferToImage(cmd,buffer,image,transition.newLayout,1,&region);
        std::swap(transition.oldLayout,transition.newLayout);
        std::swap(transition.srcAccessMask,transition.dstAccessMask);
        {
            VkDependencyInfo dependency{};
            dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
            transition.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            transition.dstStageMask = VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT;
            dependency.imageMemoryBarrierCount = 1;
            dependency.pImageMemoryBarriers = &transition;
            vkCmdPipelineBarrier2(cmd, &dependency);
        }
    });
}

void ComputeProgramComponent::SampleCounter(unsigned binding, size_t offset, std::weak_ptr<uint32_t> result)
{
    if (!m->Ready() || offset%4 || offset>=m->sizes.at(binding) || m->sizes[binding]-offset<4)
    {
        throw std::invalid_argument("Expected aligned uint32 counter");
    }
    m->renderer.ComputeQueue().Enqueue(m.get(), [state=m.get(),binding,offset,result](VkCommandBuffer cmd) {
        state->renderer.SampleCounter(cmd, state->buffers[binding].buffer, offset, result);
    });
}

void ComputeProgramComponent::Download(std::span<const std::span<std::byte>> destinations)
{
    if (!m->Ready() || destinations.size() > m->sizes.size())
    {
        throw std::invalid_argument("Invalid compute snapshot");
    }
    for (unsigned i=0; i<destinations.size(); ++i)
    {
        if (destinations[i].size() > m->sizes[i])
        {
            throw std::length_error("Compute snapshot too large");
        }
    }

    m->renderer.FinishComputeForReadback();
    for (unsigned i=0; i<destinations.size(); ++i)
    {
        const auto dst = destinations[i];
        if (!dst.empty())
        {
            CopyMapped(m->renderer.GetVKDevice(), m->buffers[i].memory, dst.size(), nullptr, dst.data());
        }
    }
}

} // namespace toy
