#pragma once

namespace toy {

// Graphics commands recorded by VKRenderer, including captures and post effects.
struct VKDrawStats
{
    unsigned int pipelineBindCount {};
    unsigned int pipelineBindSkips {};
    unsigned int descriptorBindCount {}; // vkCmdBindDescriptorSets calls, excluding push descriptors
    unsigned int descriptorBindSkips {};
    unsigned int vertexBindCount {};
    unsigned int vertexBindSkips {};
    unsigned int indexBindCount {};
    unsigned int indexBindSkips {};
    unsigned int paletteCacheHits {};
    unsigned int paletteUploads {};
    unsigned long long paletteUploadBytes {};
};

struct DebugInfo
{
    unsigned int drawCallCount {};
    unsigned int queuedItemCount {}; // バケット間の重複を含まない RenderQueue の要素数
};

//=============================================================================
// RenderStats
//  Draw() 1 回分の統計。メイン画面と全キャプチャの合計を分けて記録し、追加描画は集計から除く。
//  複数の描画パスで同じ項目を使うため、キューの項目数と実際の描画回数は別に数える。
//=============================================================================
struct RenderStats
{
    VKDrawStats vk {};
    DebugInfo main {};
    DebugInfo capture {};
    unsigned int captureCount {};    // キュー構築まで進んだキャプチャ数
    unsigned int shadowDrawCallCount {}; // main.drawCallCount の内数（全カスケード）

    void AddDrawCall(bool isCapture)
    {
        ++(isCapture ? capture : main).drawCallCount;
    }

    void RecordQueue(bool isCapture, unsigned int itemCount)
    {
        if (isCapture)
        {
            ++captureCount;
            capture.queuedItemCount += itemCount;
        }
        else
        {
            main.queuedItemCount = itemCount;
        }
    }
};

} // namespace toy
