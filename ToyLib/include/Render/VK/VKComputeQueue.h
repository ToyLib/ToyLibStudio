#pragma once

#include <vulkan/vulkan.h>
#include <algorithm>
#include <functional>
#include <span>
#include <utility>
#include <vector>

namespace toy
{
class VKComputePipeline;

// レンダースレッドで計算の記録順を管理する。owner は取り消し用の識別子で、所有権は持たない。
// リソースの差し替え前に Cancel で未記録の処理を取り消す。記録済みのコマンドには作用しない。
class VKComputeQueue
{
public:
    using Record = std::function<void(VkCommandBuffer)>;

    void Enqueue(const void* owner, Record record)
    {
        if (owner && record)
        {
            mJobs.push_back({owner, std::move(record)});
        }
    }

    void Cancel(const void* owner)
    {
        std::erase_if(mJobs, [owner](const Job& job) { return job.owner == owner; });
    }

    bool Empty() const { return mJobs.empty(); }

    void RecordAll(VkCommandBuffer cmd)
    {
        if (!cmd)
        {
            return;
        }
        for (const auto& job : mJobs)
        {
            job.record(cmd);
        }
        mJobs.clear();
    }

private:
    struct Job
    {
        const void* owner;
        Record record;
    };
    std::vector<Job> mJobs;
};

struct VKComputeOutput
{
    VkBuffer buffer;
    VkPipelineStageFlags2 nextStages;
    VkAccessFlags2 nextAccess;
};

inline constexpr uint32_t MaxComputeBindings = 4;
void RecordComputeDispatch(VkCommandBuffer cmd, const VKComputePipeline& pipeline,
                           std::span<const VkDescriptorBufferInfo> bindings,
                           std::span<const std::byte> constants, VkExtent3D groups,
                           std::span<const VKComputeOutput> outputs);
} // namespace toy
