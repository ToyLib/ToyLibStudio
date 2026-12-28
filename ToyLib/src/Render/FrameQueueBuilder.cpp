#include "FrameQueueBuilder.h"
#include "Engine/Core/Actor.h"
#include "Graphics/VisualComponent.h"
#include "Physics/BoundingVolumeComponent.h"
#include "Physics/ColliderComponent.h"
#include "Utils/FrustumUtil.h"

#include <algorithm>
#include <tuple>

namespace toy {

void FrameQueueBuilder::Build(std::span<VisualComponent* const> visuals, const Matrix4& viewProjection,
                              std::span<const Matrix4> lightMatrices, const Actor* hidden)
{
    frame.Clear();
    auto& queue = frame.queue;
    const Frustum camera = BuildFrustumFromMatrix(viewProjection);
    std::array<Frustum, kShadowMapCount> cascades;
    const size_t count = std::min(lightMatrices.size(), cascades.size());
    for (size_t c = 0; c < count; ++c)
    {
        cascades[c] = BuildFrustumFromMatrix(lightMatrices[c]);
    }

    for (auto* visual : visuals)
    {
        if (!visual || !visual->IsVisible() || (hidden && visual->GetOwner() == hidden))
        {
            continue;
        }

        // カメラ外の物体も影を落とすので、通常描画のカリングより先に収集する。
        if (count && visual->GetEnableShadow())
        {
            const auto first = static_cast<uint32_t>(queue.Items().size());
            visual->GatherShadowItems(queue);
            auto* owner = visual->GetOwner();
            auto* collider = owner ? owner->GetComponent<ColliderComponent>() : nullptr;
            const auto* bounds = collider ? collider->GetBoundingVolume() : (owner ? owner->GetComponent<BoundingVolumeComponent>() : nullptr);
            const Cube box = bounds ? bounds->GetWorldAABB() : Cube{};
            for (size_t c = 0; c < count; ++c)
            {
                if (bounds && !FrustumIntersectsAABB(cascades[c], box))
                {
                    continue;
                }
                for (uint32_t i = first; i < queue.Items().size(); ++i)
                {
                    frame.buckets.shadowCaster[c].push_back(i);
                }
            }
        }

        const auto layer = visual->GetLayer();
        if (layer == VisualLayer::Object3D || layer == VisualLayer::Effect3D)
        {
            Cube bounds;
            if (!visual->GetDisableFrustumCulling() && visual->GetCullingBounds(bounds) &&
                !FrustumIntersectsAABB(camera, bounds))
            {
                continue;
            }
        }

        const auto first = static_cast<uint32_t>(queue.Items().size());
        // 1 つのコンポーネントが複数の項目を追加できるため、追加前の末尾から順に分類する。
        visual->GatherRenderItems(queue);
        for (uint32_t i = first; i < queue.Items().size(); ++i)
        {
            Classify(i);
        }
    }
    Sort();
}

void FrameQueueBuilder::Classify(uint32_t index)
{
    auto& buckets = frame.buckets;
    const auto& item = frame.queue.Items()[index];
    if (item.pass == RenderPass::Shadow)
    {
        for (auto& cascade : buckets.shadowCaster)
        {
            cascade.push_back(index);
        }
        return;
    }
    if (render::IsUI(item))
    {
        // 画面座標の投影は UI と共有し、背景だけを先に描画する。
        if (item.layer == VisualLayer::Background2D)
        {
            buckets.background2D.push_back(index);
        }
        else
        {
            buckets.ui.push_back(index);
        }
        return;
    }

    switch (item.layer)
    {
    case VisualLayer::Sky:
        buckets.sky.push_back(index);
        break;
    case VisualLayer::OverlayScreen:
        buckets.overlayScreen.push_back(index);
        break;
    case VisualLayer::Effect3D:
        if (item.type == RenderItemType::Sprite || item.type == RenderItemType::Debug)
        {
            buckets.effectPre.push_back(index);
        }
        else
        {
            buckets.effectOverlay.push_back(index);
        }
        break;
    default:
        if (item.blend == BlendMode::Opaque)
        {
            buckets.worldOpaque.push_back(index);
        }
        else
        {
            buckets.worldTransparent.push_back(index);
        }
        break;
    }
}

static void SortBucket(const std::vector<RenderItem>& items, std::vector<uint32_t>& bucket)
{
    if (bucket.size() <= 1)
    {
        return;
    }

    std::stable_sort(
        bucket.begin(),
        bucket.end(),
        [&items](uint32_t ia, uint32_t ib)
        {
        // safety: 範囲外は末尾へ
        const bool aValid = (ia < items.size());
        const bool bValid = (ib < items.size());
        if (aValid != bValid)
        {
            return aValid;
        }
        if (!aValid && !bValid)
        {
            return false;
        }

        const RenderItem& a = items[ia];
        const RenderItem& b = items[ib];

        // 1) RenderPass（enum順）
        if (a.pass != b.pass)
        {
            return a.pass < b.pass;
        }

        // 2) VisualLayer（enum順）
        if (a.layer != b.layer)
        {
            return a.layer < b.layer;
        }

        // 3) BlendMode：Opaque を先に（Z 確定）
        const bool aOpaque = (a.blend == BlendMode::Opaque);
        const bool bOpaque = (b.blend == BlendMode::Opaque);
        if (aOpaque != bOpaque)
        {
            return aOpaque;
        }

        // 4) DrawOrder
        if (a.drawOrder != b.drawOrder)
        {
            return a.drawOrder < b.drawOrder;
        }

        // 5) 完全一致：stable_sort で投入順維持
        return false;
    }
    );
}

// Only reorder adjacent depth-writing VK meshes. Keep outlines and custom draws in place.
static void GroupOpaqueMeshes(const std::vector<RenderItem>& items, std::vector<uint32_t>& bucket)
{
    auto eligible = [&](uint32_t i) {
        if (i >= items.size())
        {
            return false;
        }
        const auto& item = items[i];
        return item.pipeline.IsValidVK() && item.depthTest && item.depthWrite &&
               item.blend == BlendMode::Opaque &&
               (item.type == RenderItemType::Mesh || item.type == RenderItemType::SkinnedMesh);
    };
    auto key = [&](uint32_t i) {
        const auto& item = items[i];
        return std::tuple{reinterpret_cast<uintptr_t>(item.pipeline.ptrVKPipeline),
                          reinterpret_cast<uintptr_t>(item.material.ptr),
                          reinterpret_cast<uintptr_t>(item.texture.ptr),
                          reinterpret_cast<uintptr_t>(item.geometry.ptr)};
    };
    for (auto first = bucket.begin(); first != bucket.end();)
    {
        if (!eligible(*first))
        {
            ++first;
            continue;
        }
        const auto& base = items[*first];
        auto last = first + 1;
        while (last != bucket.end() && eligible(*last))
        {
            const auto& next = items[*last];
            if (next.drawOrder != base.drawOrder || next.layer != base.layer || next.pass != base.pass)
            {
                break;
            }
            ++last;
        }
        if (last - first > 1)
        {
            std::stable_sort(first, last, [&](uint32_t a, uint32_t b) { return key(a) < key(b); });
        }
        first = last;
    }
}

void FrameQueueBuilder::Sort()
{
    auto& buckets = frame.buckets;
    const auto& items = frame.queue.Items();
    SortBucket(items, buckets.background2D);
    SortBucket(items, buckets.sky);
    SortBucket(items, buckets.worldOpaque);
    GroupOpaqueMeshes(items, buckets.worldOpaque);
    SortBucket(items, buckets.effectPre);
    SortBucket(items, buckets.worldTransparent);
    SortBucket(items, buckets.effectOverlay);
    SortBucket(items, buckets.overlayScreen);
    SortBucket(items, buckets.ui);

    for (auto& bucket : buckets.shadowCaster)
    {
        std::stable_sort(
            bucket.begin(),
            bucket.end(),
            [&](uint32_t a, uint32_t b)
            {
            const RenderItem& A = items[a];
            const RenderItem& B = items[b];

            // 0) safety: Shadow 以外が混入していたら後ろへ
            const bool aShadow = (A.pass == RenderPass::Shadow);
            const bool bShadow = (B.pass == RenderPass::Shadow);
            if (aShadow != bShadow)
            {
                return aShadow;
            }

            // 1) pipeline/shader でまとめる（SetActive / bind 削減）
            const uint64_t aKey = pipelineSortKey(A.pipeline);
            const uint64_t bKey = pipelineSortKey(B.pipeline);
            if (aKey != bKey)
            {
                return aKey < bKey;
            }

            // 2) geometry でまとめる（VAO bind 削減）
            if (A.type != RenderItemType::Particle)
            {
                if (A.geometry.ptr != B.geometry.ptr)
                {
                    return A.geometry.ptr < B.geometry.ptr;
                }
            }

            // 3) Skinned をまとめる（任意）
            const bool aSkinned = (A.type == RenderItemType::SkinnedMesh);
            const bool bSkinned = (B.type == RenderItemType::SkinnedMesh);
            if (aSkinned != bSkinned)
            {
                return aSkinned;
            }

            return false; // stable_sort に任せる（投入順維持）
        }
        );
    }
}

} // namespace toy
