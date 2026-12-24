//======================================================================
// Render/VK/VKRenderer_Skinned.cpp
//  スキンメッシュのボーン行列を描画単位で管理する（set 2）。
//  同じフレームで複数の個体を描いても行列が上書きされないよう、異なる姿勢に別スロットを割り当てる。
//======================================================================

#include "Utils/Log.h"
#include "Render/VK/VKRenderer.h"
#include "Pipeline/VKMeshPipelineNames.h"

#include "Asset/Material/ITextureGPU.h"
#include "Asset/Material/Texture.h"
#include "Render/LightingManager.h"
#include "Render/VK/Pipeline/VKPipeline.h"
#include "Render/VK/VKTextureGPU.h"
#include "Render/VK/VKUtil.h"

#include <cstring>
#include <unordered_map>

namespace toy
{

//--------------------------------------------------------------
// “基準Pipeline” から setLayout を取る
//--------------------------------------------------------------
static VkDescriptorSetLayout GetPipelineSetLayout(VKPipelineLibrary& lib, const char* pipelineName, uint32_t setIndex)
{
    auto* p = lib.Get(pipelineName);
    if (!p)
    {
        return VK_NULL_HANDLE;
    }
    return p->GetSetLayout(setIndex);
}

//==============================================================
// 描画ごとのボーン行列とディスクリプタセットの確保
//==============================================================
VkDescriptorSet VKRenderer::AcquireSkinnedSet(const Matrix4* palette, uint32_t paletteCount, const char* pipelineName)
{
    if (!mContext.Device() || !mDescPool || !pipelineName)
    {
        return VK_NULL_HANDLE;
    }
    if (!palette || paletteCount == 0)
    {
        return VK_NULL_HANDLE;
    }
    if (paletteCount > kPaletteSanityCap)
    {
        // シェーダ側は runtime-sized array なので設計上の上限は無いが、
        // 壊れたデータで無制限に確保してしまうのを防ぐための安全弁。
        static bool s_warned = false;
        if (!s_warned)
        {
            toy::LogWarn("[VK] AcquireSkinnedSet: paletteCount=%u exceeds sanity cap (%u), clamped. Data may be corrupted.",
                         paletteCount, kPaletteSanityCap);
            s_warned = true;
        }
        paletteCount = kPaletteSanityCap;
    }

    const size_t frameCount = mFrame.Count();
    if (frameCount == 0 || mFrame.Index() >= frameCount)
    {
        return VK_NULL_HANDLE;
    }

    if (mSkinnedSlots.size() != frameCount)
    {
        mSkinnedSlots.resize(frameCount);
    }
    if (mSkinnedSlotCursor.size() != frameCount)
    {
        mSkinnedSlotCursor.resize(frameCount, 0);
    }

    // Shadow and World share set 2. A reused source address can hold a new pose.
    const auto found = mPaletteSlots.find(palette);
    if (found != mPaletteSlots.end())
    {
        const auto& cached = mSkinnedSlots[mFrame.Index()][found->second];
        if (cached.snapshot.size() == paletteCount &&
            std::memcmp(cached.snapshot.data(), palette, paletteCount * sizeof(Matrix4)) == 0)
        {
            ++mRenderStats.vk.paletteCacheHits;
            return cached.set;
        }
    }

    const uint32_t idx = mSkinnedSlotCursor[mFrame.Index()];
    // カーソルは確保成功後にインクリメント（失敗時の early return でずれないように）

    const bool isNewSlot = (idx >= mSkinnedSlots[mFrame.Index()].size());
    if (isNewSlot)
    {
        mSkinnedSlots[mFrame.Index()].push_back(SkinnedPaletteSlot{});
    }

    SkinnedPaletteSlot& s = mSkinnedSlots[mFrame.Index()][idx];

    const VkDeviceSize requiredBytes = sizeof(float) * 16 * static_cast<VkDeviceSize>(paletteCount);

    // 新規スロット、または前回よりボーン数が増えた場合だけバッファを（再）確保する。
    // 同一frameIndexのスロットはBeginFrame()のfence waitでGPU使用完了が保証された後に
    //   触るので、ここでバッファを破棄・差し替えても安全。
    if (isNewSlot || paletteCount > s.capacity)
    {
        if (s.ubo != VK_NULL_HANDLE)
        {
            vkDestroyBuffer(mContext.Device(), s.ubo, nullptr);
            s.ubo = VK_NULL_HANDLE;
        }
        if (s.mem != VK_NULL_HANDLE)
        {
            if (s.mapped) vkUnmapMemory(mContext.Device(), s.mem);
            s.mapped = nullptr;
            vkFreeMemory(mContext.Device(), s.mem, nullptr);
            s.mem = VK_NULL_HANDLE;
        }
        s.capacity = 0;

        if (!CreateBufferHostVisible(requiredBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, s.ubo, s.mem))
        {
            return VK_NULL_HANDLE;
        }
        s.capacity = paletteCount;

        // descriptor set 自体は初回のみ確保し、以降は使い回す
        if (s.set == VK_NULL_HANDLE)
        {
            VkDescriptorSetLayout set2 = GetPipelineSetLayout(mPipelines, pipelineName, 2);
            if (set2 == VK_NULL_HANDLE)
            {
                // 最後の保険（運用上 set=2 layout は SkinnedMesh と共通であるべき）
                set2 = GetPipelineSetLayout(mPipelines, vkmesh::Skinned, 2);
            }

            if (set2 == VK_NULL_HANDLE)
            {
                toy::LogError("[VK] AcquireSkinnedSet: set2 layout null pipe=%s", pipelineName);
                vkDestroyBuffer(mContext.Device(), s.ubo, nullptr);
                vkFreeMemory(mContext.Device(), s.mem, nullptr);
                s.ubo = VK_NULL_HANDLE;
                s.mem = VK_NULL_HANDLE;
                s.capacity = 0;
                return VK_NULL_HANDLE;
            }

            VkDescriptorSetAllocateInfo ai{};
            ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
            ai.descriptorPool = mDescPool;
            ai.descriptorSetCount = 1;
            ai.pSetLayouts = &set2;

            if (vkAllocateDescriptorSets(mContext.Device(), &ai, &s.set) != VK_SUCCESS || s.set == VK_NULL_HANDLE)
            {
                vkDestroyBuffer(mContext.Device(), s.ubo, nullptr);
                vkFreeMemory(mContext.Device(), s.mem, nullptr);
                s.ubo = VK_NULL_HANDLE;
                s.mem = VK_NULL_HANDLE;
                s.capacity = 0;
                s.set = VK_NULL_HANDLE;
                return VK_NULL_HANDLE;
            }
        }

        // バッファの実体が変わった（新規 or 差し替え）ので descriptor を書き直す
        VkDescriptorBufferInfo bi{};
        bi.buffer = s.ubo;
        bi.offset = 0;
        bi.range = requiredBytes;

        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = s.set;
        w.dstBinding = 0;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w.pBufferInfo = &bi;

        vkUpdateDescriptorSets(mContext.Device(), 1, &w, 0, nullptr);
    }

    // 確保成功後にインクリメント（失敗時の early return でずれないように）
    if (!s.mapped)
    {
        void* mapped = nullptr;
        if (vkMapMemory(mContext.Device(), s.mem, 0, VK_WHOLE_SIZE, 0, &mapped) != VK_SUCCESS)
        {
            return VK_NULL_HANDLE;
        }
        s.mapped = mapped;
    }
    std::memcpy(s.mapped, palette, requiredBytes);
    s.snapshot.assign(palette, palette + paletteCount);
    mPaletteSlots[palette] = idx;
    ++mSkinnedSlotCursor[mFrame.Index()];
    ++mRenderStats.vk.paletteUploads;
    mRenderStats.vk.paletteUploadBytes += requiredBytes;

    return s.set;
}

} // namespace toy
