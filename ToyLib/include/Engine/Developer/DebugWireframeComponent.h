#pragma once

#include "Graphics/Mesh/WireframeComponent.h"
#include <optional>

namespace toy {

//======================================================================
// DebugWireframeComponent
//----------------------------------------------------------------------
// ・コライダーの境界をワイヤーフレームで描画するコンポーネント
// ・WireframeComponent を継承し、デバッグ表示用の描画順とレイヤーを既定値にする。
// ・AreCollidersVisible() が有効な場合だけ描画キューに追加する。
//======================================================================
class DebugWireframeComponent : public WireframeComponent
{
public:
    DebugWireframeComponent(
        class Actor* owner,
        int drawOrder = 1000,
        VisualLayer layer = VisualLayer::Effect3D
    );

    //==============================================================
    // デバッグ表示の判定後、形状と描画状態の設定は基底クラスに任せる。
    //==============================================================
    void GatherRenderItems(RenderQueue& queue) override;
    void SetBoxWorld(std::optional<Matrix4> world) { mBoxWorld = world; }

private:
    std::optional<Matrix4> mBoxWorld;
};

} // namespace toy
