#pragma once

#include "Graphics/Mesh/WireframeComponent.h"

namespace toy {

//======================================================================
// DebugWireframeComponent
//----------------------------------------------------------------------
// ・デバッグ用途専用のワイヤーフレーム描画コンポーネント
// ・WireframeComponent を継承し、デバッグ表示用の描画順とレイヤーを既定値にする。
// ・IsDebugWireVisible() が有効な場合だけ描画キューに追加する。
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
};

} // namespace toy
