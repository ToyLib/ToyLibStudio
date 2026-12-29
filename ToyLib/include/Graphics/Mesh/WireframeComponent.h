// Graphics/Mesh/WireframeComponent.h
#pragma once

#include "Graphics/VisualComponent.h"
#include "Render/RenderQueue.h"

#include <memory>
#include <span>
#include <vector>

namespace toy {

//=============================================================================
// WireframeComponent
//  独立した線分、連続した折れ線、閉じた輪郭を単色で描く。
//  頂点を直接渡す場合と、作成済みの頂点バッファを渡す場合で設定方法が異なる。
//=============================================================================
class WireframeComponent : public VisualComponent
{
public:
    WireframeComponent(class Actor* owner,
                       int drawOrder,
                       VisualLayer layer = VisualLayer::Object3D);

    void GatherRenderItems(RenderQueue& out) override;


    // indexed が true ならインデックスを、false なら頂点を2個ずつ線分にする。
    // 使用中のバッファを直接差し替える場合は、呼び出し側でGPUの参照完了を保証する。
    void SetVertexArray(std::shared_ptr<class VertexArray> vertex, bool indexed = false)
    {
        mWireGeometry = std::move(vertex);
        mIndexed = indexed;
        mDrawPolyline = false;
        mPolylinePoints.clear();
    }

    // Actor のローカル座標。SetLines は頂点を2個ずつ線分として扱う。
    // 空または組を作れない頂点列を渡すと描画を消す。
    void SetLines(std::span<const Vector3> endpoints);
    // Actor のローカル座標を順につなぐ。3 頂点以上で closed を指定すると閉じる。
    // 入力をコピーし、2 頂点未満なら描画を消す。GPU の更新は描画時に行う。
    void SetPolyline(std::span<const Vector3> points, bool closed = false);
    // ローカル座標の頂点を順につなぎ、最後の頂点から先頭へ閉じる。3頂点未満で描画を消す。
    void SetPolygonOutline(std::span<const Vector3> vertices);
    // 深度テストは有効のまま、深度バッファへの書き込みだけを切り替える。
    void SetDepthWrite(bool enabled) { mDepthWrite = enabled; }

    void SetColor(const Vector3& color) { mColor = color; }

    static void QueueSegments(RenderQueue& queue, const VisualComponent& visual,
                              VertexArray& geometry, bool indexed, const Matrix4& world,
                              const Vector3& color, int drawOrder, bool depthWrite,
                              const std::string& pipeline = {});

protected:
    void QueueLines(RenderQueue& queue, int drawOrder) const;
    void QueueLines(RenderQueue& queue, int drawOrder, const Matrix4& world) const;
    // 渡した行列で頂点を変換する。登録した頂点配列はGPUの参照が終わるまで呼び出し側で保持する。
    void QueueLines(RenderQueue& queue, VertexArray& geometry, bool indexed,
                    const Matrix4& world, const Vector3& color, int drawOrder) const;

private:
    std::shared_ptr<class VertexArray> mWireGeometry;
    std::vector<Vector3> mPolylinePoints;
    bool mDrawPolyline{};
    bool mClosedPolyline{};
    bool mIndexed{};
    bool mDepthWrite{true};
    Vector3 mColor{1.0f, 1.0f, 1.0f};
};

} // namespace toy
