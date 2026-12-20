#pragma once
#include <optional>

#include <vulkan/vulkan.h>
#include <string>
#include <vector>
#include <cstdint>

namespace toy
{

struct VKDescriptorBindingDesc
{
    uint32_t            binding { 0 };
    VkDescriptorType    type    { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER };
    uint32_t            count   { 1 };
    VkShaderStageFlags  stages  { 0 };
};

struct VKDescriptorSetLayoutDesc
{
    uint32_t set { 0 }; // シェーダーの set 番号。定義を並べた順序には依存しない。
    std::vector<VKDescriptorBindingDesc> bindings {};
};

struct VKPushConstantDesc
{
    VkShaderStageFlags stages { 0 };
    uint32_t offset           { 0 };
    uint32_t size             { 0 };
};

struct VKPipelineDesc
{
    //==========================================================
    // Blend mode
    //==========================================================
    enum class BlendMode
    {
        Opaque,
        Alpha,
        Additive
    };

    // 頂点・フラグメントシェーダーの SPIR-V ファイル。
    std::string vsPath;
    std::string fsPath;

    // パイプライン作成時に確定する深度テストと書き込みの設定。
    bool depthTest  { true };
    bool depthWrite { true };

    // 不透明、アルファ合成、加算合成を切り替える。
    BlendMode blendMode { BlendMode::Opaque };

    VkCullModeFlags cullMode { VK_CULL_MODE_BACK_BIT };

    // 投影やビューポートによる上下反転を考慮し、カリングで残す面の頂点順を指定する。
    VkFrontFace frontFace { VK_FRONT_FACE_COUNTER_CLOCKWISE };

    // 通常のメッシュや四角形には TRIANGLE_LIST、デバッグ用の線には LINE_LIST を使う。
    VkPrimitiveTopology topology { VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST };

    // 描画先のカラーアタッチメント数。深度は含めないため、通常描画では 1、影の深度描画では 0。
    uint32_t colorAttachmentCount { 1 };

    // 影の自己遮蔽による縞模様を抑える。バイアス値はパイプライン作成時に固定する。
    bool  depthBiasEnable         { false };
    float depthBiasConstantFactor { 0.0f };
    float depthBiasClamp          { 0.0f };
    float depthBiasSlopeFactor    { 0.0f };

    enum class VertexLayout
    {
        Sprite_Pos3Nrm3Uv2, // 8 floats interleaved (32 bytes)
        Mesh_Pos3Nrm3Uv2,   // same as sprite for now
        Skinned_Pos3Nrm3Uv2_Bone4U32_Weight4, // 64 bytes
        Vec2_Pos2,          // 2 floats interleaved (8 bytes)
        PointCloud,
        Particle_Pos3Uv2_InstPos3Life1,

        // 同じ頂点バッファからシェーダーが参照する属性だけを取り出す。
        Mesh_Pos3,                       // stride 32, location 0
        Mesh_Pos3Uv2,                    // stride 32, locations 0, 2
        Skinned_Pos3_Bone4U32_Weight4    // stride 64, locations 0, 3, 4
    };

    VertexLayout layout { VertexLayout::Sprite_Pos3Nrm3Uv2 };

    // パイプラインごとに Push Descriptor を使えるのは最大 1 セット。
    std::optional<uint32_t> pushDescriptorSet;

    // 各シェーダーステージが共有するセット定義と Push Constants の範囲。
    std::vector<VKDescriptorSetLayoutDesc> setLayouts {};
    std::vector<VKPushConstantDesc>        pushConstants {};
};

struct VKRenderingFormats
{
    VkFormat color;
    VkFormat depth;
    bool Valid() const { return color != VK_FORMAT_UNDEFINED || depth != VK_FORMAT_UNDEFINED; }
};

// Vulkan の描画パイプラインと、その生成時に決まるレイアウトを管理する。
class VKPipeline
{
public:
    VKPipeline() = default;
    ~VKPipeline();

    VKPipeline(const VKPipeline&) = delete;
    VKPipeline& operator=(const VKPipeline&) = delete;

    bool Create(VkDevice device,
                VKRenderingFormats formats,
                VkExtent2D extent,
                const VKPipelineDesc& desc);

    void Destroy();

    bool IsValid() const { return mPipeline != VK_NULL_HANDLE; }

    VkPipeline       GetPipeline()       const { return mPipeline; }
    VkPipelineLayout GetPipelineLayout() const { return mLayout;   }

    void Bind(VkCommandBuffer cmd) const;

    //==============================================================
    // DescriptorSetLayout access
    //==============================================================
    VkDescriptorSetLayout GetSetLayout(uint32_t setIndex) const
    {
        if (setIndex >= (uint32_t)mSetLayouts.size())
        {
            return VK_NULL_HANDLE;
        }
        return mSetLayouts[setIndex];
    }

    uint32_t GetSetLayoutCount() const
    {
        return (uint32_t)mSetLayouts.size();
    }

    // 描画と Shader Reflection の検査で同じ頂点属性を使い、定義のずれを防ぐ。
    static void BuildVertexInput(VKPipelineDesc::VertexLayout layout,
                                 std::vector<VkVertexInputBindingDescription>& outBindings,
                                 std::vector<VkVertexInputAttributeDescription>& outAttrs);

private:
    VkDevice         mDevice   { VK_NULL_HANDLE };
    VkPipeline       mPipeline { VK_NULL_HANDLE };
    VkPipelineLayout mLayout   { VK_NULL_HANDLE };

    std::vector<VkDescriptorSetLayout> mSetLayouts {};
};

} // namespace toy
