#pragma once

#include "Render/RenderQueue.h"
#include <cstdint>
#include <vector>

namespace toy {

namespace render {

inline bool IsUI(const RenderItem& item)
{
    return item.pass == RenderPass::UI || item.layer == VisualLayer::UI;
}

} // namespace render

constexpr int kShadowCascadeCountMax = 2;
constexpr int kSpotShadowCount = 2;
constexpr int kSpotShadowSize = 1024;
constexpr int kShadowMapCount = kShadowCascadeCountMax + kSpotShadowCount;

//==============================================================================
// FrameBuckets
//  FrameQueue::queue.Items() のインデックスを描画用途ごとに保持する。
//  両方の影カスケードに含まれる項目も、描画データを複製せず同じインデックスを参照する。
//==============================================================================
struct FrameBuckets
{
    // World
    std::vector<uint32_t> worldOpaque;
    std::vector<uint32_t> worldTransparent;
    std::vector<uint32_t> effectPre;
    std::vector<uint32_t> effectOverlay;

    // Other passes
    std::vector<uint32_t> background2D;
    std::vector<uint32_t> sky;
    std::vector<uint32_t> overlayScreen;
    std::vector<uint32_t> ui;

    // Shadow caster (RenderPass::Shadow) — カスケードごとに分離
    //  （各カスケードのライト視錐台と交差する item だけをそのカスケードへ積む）
    std::vector<uint32_t> shadowCaster[kShadowMapCount];

    void Clear()
    {
        worldOpaque.clear();
        worldTransparent.clear();
        effectPre.clear();
        effectOverlay.clear();
        background2D.clear();
        sky.clear();
        overlayScreen.clear();
        ui.clear();
        for (auto& b : shadowCaster)
        {
            b.clear();
        }
    }
};

// 1 視点分の描画データ。各バケットのインデックスは同じ queue に対してのみ有効。
struct FrameQueue
{
    RenderQueue queue;
    FrameBuckets buckets;

    void Clear()
    {
        queue.Clear();
        buckets.Clear();
    }

    // ソート済みの順序を保ち、キュー外のインデックスは読み飛ばす。
    void ForEachInBucket(const std::vector<uint32_t>& bucket, auto&& visit) const
    {
        const auto& items = queue.Items();
        for (auto index : bucket)
        {
            if (index < items.size())
            {
                visit(items[index]);
            }
        }
    }
};

} // namespace toy
