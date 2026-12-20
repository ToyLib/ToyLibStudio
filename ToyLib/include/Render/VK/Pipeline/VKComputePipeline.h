#pragma once

#include "Render/VK/Pipeline/VKPipeline.h" // VKDescriptorSetLayoutDesc / VKPushConstantDesc を流用

#include <vulkan/vulkan.h>
#include <string>
#include <vector>

namespace toy
{

// コンピュートシェーダーの SPIR-V と、実行時に使うリソースのレイアウトを指定する。
struct VKComputePipelineDesc
{
    // 実行時に読み込むコンパイル済み SPIR-V のパス。
    std::string csPath;

    // CPU が要素数からグループ数を計算する場合、Debug で (localSizeX, 1, 1) と照合する。
    // グループ数を直接指定する場合は 0 とし、シェーダーの各軸のサイズを固定しない。
    uint32_t localSizeX{};

    // Push Descriptor を使うセット番号。通常のセットだけを使う場合は未指定にする。
    std::optional<uint32_t> pushDescriptorSet;
    std::vector<VKDescriptorSetLayoutDesc> setLayouts {};
    std::vector<VKPushConstantDesc>        pushConstants {};
};


// 計算シェーダーを Vulkan のパイプラインに組み立て、ディスパッチに必要なレイアウトを保持する。
class VKComputePipeline
{
public:
    VKComputePipeline() = default;
    ~VKComputePipeline();

    VKComputePipeline(const VKComputePipeline&) = delete;
    VKComputePipeline& operator=(const VKComputePipeline&) = delete;

    bool Create(VkDevice device, const VKComputePipelineDesc& desc);

    // 作品用 Compute の規約に沿って set 0 に Storage Buffer を binding 0 から連番で配置する。
    // bytes は先頭から渡す Push Constants のバイト数。
    bool CreateStorage(VkDevice device, const std::string& path, uint32_t bindings, uint32_t bytes, uint32_t localSizeX = 0);
    void Destroy();

    bool IsValid() const { return mPipeline != VK_NULL_HANDLE; }

    VkPipeline       GetPipeline()       const { return mPipeline; }
    VkPipelineLayout GetPipelineLayout() const { return mLayout;   }

    void Bind(VkCommandBuffer cmd) const;

private:
    VkDevice         mDevice   { VK_NULL_HANDLE };
    VkPipeline       mPipeline { VK_NULL_HANDLE };
    VkPipelineLayout mLayout   { VK_NULL_HANDLE };

    std::vector<VkDescriptorSetLayout> mSetLayouts {};
};

} // namespace toy
