#pragma once
#include "Graphics/VisualComponent.h"
#include "Utils/MathUtil.h"
#include <memory>
#include <string>
#include <vector>

namespace toy {

//==============================================================================
// FootSpriteComponent
//  - Actor の足元に「地面に貼り付く板ポリ（スプライト）」を描く
//  - 影（簡易シャドウ） / ロックオンリング / 範囲表示 / 足元エフェクト等の基底
//
// 地面への追従設定
//  - SnapToGround  : 地面高さにスナップ（めり込み防止）
//  - AlignToGround : 地面法線に沿って傾ける（斜面追従）
//
// 前提
//  - GravityComponent がある Actor のみ「地面情報」を取得して追従する
//  - Gravity が無い Actor は従来どおり “Ownerの位置” を使って描画
//==============================================================================
class FootSpriteComponent : public VisualComponent
{
public:
    FootSpriteComponent(class Actor* owner,
                        int drawOrder = 10,
                        VisualLayer layer = VisualLayer::Object3D);

    virtual ~FootSpriteComponent() = default;

    //--------------------------------------------------------------------------
    // RenderQueue（新パス）
    //--------------------------------------------------------------------------
    void GatherRenderItems(class RenderQueue& queue) override;

    //--------------------------------------------------------------------------
    // Size (world units)
    //  - width : X 方向の幅
    //  - depth : Z 方向の奥行（※内部的にはYスケールに入る。寝かせるため）
    //--------------------------------------------------------------------------
    void SetSize(float width, float depth) { mWidth = width; mDepth = depth; }
    void SetWidth(float w) { mWidth = w; }
    void SetDepth(float d) { mDepth = d; }

    //--------------------------------------------------------------------------
    // Offset (足元基準)
    //--------------------------------------------------------------------------
    void SetOffsetPosition(const Vector3& v) { mOffsetPosition = v; }

    //--------------------------------------------------------------------------
    // Additional scale (演出用)
    //--------------------------------------------------------------------------
    void SetOffsetScale(float s) { mOffsetScale = s; }

    //--------------------------------------------------------------------------
    // Rotation on ground (Yaw)
    //--------------------------------------------------------------------------
    void SetYaw(float rad) { mYaw = rad; }

    //--------------------------------------------------------------------------
    // Unlit parameters
    //--------------------------------------------------------------------------
    void SetTint(const Vector3& c) { mTint = c; }
    void SetAlpha(float a) { mAlpha = a; }

    //--------------------------------------------------------------------------
    // Ground follow options
    //--------------------------------------------------------------------------
    void SetSnapToGround(bool on) { mSnapToGround = on; }
    bool GetSnapToGround() const  { return mSnapToGround; }

    void SetAlignToGround(bool on) { mAlignToGround = on; }
    bool GetAlignToGround() const  { return mAlignToGround; }

    void SetFitToGroundPlane(bool on) { mFitToGroundPlane = on; }
    bool GetFitToGroundPlane() const { return mFitToGroundPlane; }

    void SetGroundLift(float y) { mGroundLift = y; }
    float GetGroundLift() const { return mGroundLift; }


protected:
    //--------------------------------------------------------------------------
    // World matrix builder
    //--------------------------------------------------------------------------
    virtual Matrix4 BuildWorldMatrix() const;

    //--------------------------------------------------------------------------
    // Pre/Post draw hooks
    //--------------------------------------------------------------------------
    virtual void PreDraw()  {}
    virtual void PostDraw() {}

protected:
    //--------------------------------------------------------------------------
    // Transform parameters (world units)
    //--------------------------------------------------------------------------
    float   mWidth  { 1.0f };
    float   mDepth  { 1.0f };

    Vector3 mOffsetPosition { Vector3::Zero };
    float   mOffsetScale    { 1.0f };
    float   mYaw            { 0.0f };

    //--------------------------------------------------------------------------
    // Ground follow params
    //--------------------------------------------------------------------------
    bool RefreshGroundPlanes() const;
    float SurfaceY(const Vector3& point, float groundY) const;

private:
    struct Plane
    {
        float x, y, z, halfSize;
        bool operator==(const Plane&) const = default;
    };
    bool mFitToGroundPlane { false };
    mutable std::vector<Plane> mPlanes;

protected:
    bool  mSnapToGround        { true };
    bool  mAlignToGround       { false };
    float mGroundLift          { 0.02f };

    //--------------------------------------------------------------------------
    // Unlit parameters
    //--------------------------------------------------------------------------
    Vector3 mTint         { 1.0f, 1.0f, 1.0f };
    float   mAlpha        { 1.0f };
};

} // namespace toy
