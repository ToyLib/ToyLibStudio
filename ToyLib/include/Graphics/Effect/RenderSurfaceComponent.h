#pragma once
#include "Graphics/Effect/SceneCaptureTypes.h"

//==============================================================================
// RenderSurfaceComponent
//  - レンダーターゲットなどの画像を 3D 空間の平面に表示する。
//  - 基本は Object3D レイヤーで描画（鏡 / モニタ / スクリーン等の用途）
//==============================================================================

#include "Graphics/VisualComponent.h"
#include "Utils/MathUtil.h" // Vector3, Matrix4 など

#include <memory>

namespace toy {

//==============================================================================
// RenderSurfaceComponent
//==============================================================================
class RenderSurfaceComponent : public VisualComponent
{
public:
    // 3D 置物の板ポリとして描画するので基本は Object3D レイヤー
    RenderSurfaceComponent(class Actor* owner, int drawOrder = 100);

    // VisualComponent
    void GatherRenderItems(RenderQueue& queue) override;
    //==========================================================================
    // 演出パラメータ
    //==========================================================================
    void SetFlip(bool flipX, bool flipY) { mFlipX = flipX; mFlipY = flipY; }
    void SetOpacity(float a) { mOpacity = a; }
    void SetTint(const Vector3& tint) { mTint = tint; }
    void SetScanlineStrength(float a) { mScanlineStrength = a; }

    void SetScale(float scX, float scY) { mScaleX = scX; mScaleY = scY; }

    bool    GetFlipX()   const { return mFlipX; }
    bool    GetFlipY()   const { return mFlipY; }
    float   GetOpacity() const { return mOpacity; }
    Vector3 GetTint()    const { return mTint; }

    void SetSurfaceMode(SurfaceMode mode) { mMode = mode; }

private:
    //==========================================================================
    // パラメータ
    //==========================================================================
    bool  mFlipX   { true };
    bool  mFlipY   { true };

    float mScaleX  { 1.0f };
    float mScaleY  { 1.0f };

    float   mOpacity { 1.0f };
    Vector3 mTint    { 1.0f, 1.0f, 1.0f };
    
    float mScanlineStrength { 1.0f };

    SurfaceMode mMode { SurfaceMode::Mirror };
};

} // namespace toy
