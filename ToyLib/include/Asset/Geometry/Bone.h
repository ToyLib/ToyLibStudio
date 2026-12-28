#pragma once

namespace toy {

// 1頂点あたり影響を持つボーン数（最大4本）
constexpr unsigned int NUM_BONES_PER_VERTEX = 4;

// glTF の JOINTS_0 と WEIGHTS_0 を同じ添字のまま受け取り、描画用に正規化する。
struct VertexBoneData
{
    unsigned int IDs[NUM_BONES_PER_VERTEX]{};     // ボーンID
    float        Weights[NUM_BONES_PER_VERTEX]{}; // 各ボーンのウェイト

    // しきい値未満の影響を除き、ID と重みの組を重みの降順に並べる。
    // 残った重みの合計を 1 に揃える。すべて 0 ならそのまま残す。
    void NormalizeWeights(float minWeightThreshold);
};

} // namespace toy
