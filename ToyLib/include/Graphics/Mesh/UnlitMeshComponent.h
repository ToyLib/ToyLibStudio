#pragma once

#include "Graphics/VisualComponent.h"

#include <span>

namespace toy {

// 照明計算を省いた三角形メッシュ。テクスチャ指定を省くと、白テクスチャに色を掛けて描く。
class UnlitMeshComponent : public VisualComponent
{
public:
    struct Style
    {
        Vector3 color { 1.0f, 1.0f, 1.0f };
        float opacity { 1.0f }; // 0〜1。描画時に VisualComponent のアルファ倍率を掛ける。
        bool depthWrite { true }; // 半透明の面で奥の描画を妨げたくない場合は false にする。
        bool cullBackFaces { false }; // true で背面を省き、false で両面を描く。
        Vector3 offset { Vector3::Zero };
        bool useFog { false }; // シーンのフォグを適用するか。
    };

    UnlitMeshComponent(Actor* owner, int drawOrder = 100,
                       VisualLayer layer = VisualLayer::Object3D);
    ~UnlitMeshComponent() override;

    // 位置・法線・UVの頂点レイアウトを使う。三角形のインデックスは省略できる。
    void SetVertexArray(std::shared_ptr<VertexArray> geometry);

    // Actor のローカル座標で指定した頂点を 3 個ずつ三角形として扱う。空の配列や端数がある入力では形状を解除する。
    void SetTriangles(std::span<const Vector3> vertices);
    void SetStyle(const Style& style) { mStyle = style; }

    void GatherRenderItems(RenderQueue& queue) override;

    // 1つの描画Componentから複数のメッシュを登録するときに使う。
    // 頂点配列はGPUの参照が終わるまで呼び出し側で保持する。
    static void QueueMesh(RenderQueue& queue, const VisualComponent& visual,
                          VertexArray& geometry, const Style& style, int drawOrder);

private:
    Style mStyle;
};

} // namespace toy
