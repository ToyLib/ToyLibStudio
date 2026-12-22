#pragma once

#include "Render/FrameQueue.h"
#include <array>
#include <functional>
#include <span>

namespace toy {

class VisualComponent;

//=============================================================================
// FrameQueueBuilder
//  視点ごとに描画項目を収集し、用途別に分類して描画順を決める。
//  描画先の切り替えとライト行列の更新は呼び出し側で行う。
//=============================================================================
struct FrameQueueBuilder
{
    FrameQueue& frame;
    std::function<uint64_t(const PipelineHandle&)> pipelineSortKey;

    void Build(std::span<VisualComponent* const> visuals, const Matrix4& viewProjection,
               std::span<const Matrix4> lightMatrices,
               const class Actor* hidden = nullptr);
    void Classify(uint32_t index);
    void Sort();
};

} // namespace toy
