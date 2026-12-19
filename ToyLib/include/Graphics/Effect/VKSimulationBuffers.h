#pragma once
#include "Render/VK/VKComputeQueue.h"
#include <array>
#include <memory>

namespace toy {
class VKRenderer;

// 予約側と記録済みの読み取り位置を分離する。描画は記録済みの結果だけを参照する。
class VKSimulationBuffers
{
public:
    VKSimulationBuffers() = default;
    VKSimulationBuffers(const VKSimulationBuffers&) = delete;
    VKSimulationBuffers& operator=(const VKSimulationBuffers&) = delete;

    void Reset(VKRenderer& renderer, std::span<const std::byte> initial);
    void Release(VKRenderer& renderer, std::unique_ptr<VKComputePipeline> pipeline);
    void UploadCPU(VKRenderer& renderer, std::span<const std::byte> data);
    VkBuffer Current() const { return mBuffers[mRead]; }
    VkDeviceMemory Memory() const { return mMemory[mRead]; }

    template<class Params>
    void Dispatch(VKComputeQueue& queue, const VKComputePipeline& pipeline, Params params, uint32_t groups)
    {
        // 同一フレームに複数回予約した場合も、直前の書き込み先を次の入力にする。
        // mRead は記録時に切り替え、まだ実行を予約しただけの出力を描画側に公開しない。
        const auto next = mQueued ^ 1u;
        const auto src = mBuffers[mQueued], dst = mBuffers[next];
        queue.Enqueue(this, [this, &pipeline, params, groups, src, dst, next](VkCommandBuffer cmd) {
            const VkDescriptorBufferInfo bindings[] = {{src, 0, VK_WHOLE_SIZE}, {dst, 0, VK_WHOLE_SIZE}};
            const VKComputeOutput output{dst,
                VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT |
                    VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT,
                VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT};
            RecordComputeDispatch(cmd, pipeline, bindings, std::as_bytes(std::span{&params, 1}),
                                  {groups, 1, 1}, std::span{&output, 1});
            mRead = next;
        });
        mQueued = next;
    }

private:
    std::array<VkBuffer, 2> mBuffers{};
    std::array<VkDeviceMemory, 2> mMemory{};
    unsigned mRead = 0, mQueued = 0;
};
} // namespace toy
