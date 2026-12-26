#pragma once
#include "Graphics/Billboard/BillboardTypes.h"

#include "Graphics/VisualComponent.h"

namespace toy {

//======================================================================
// BillboardComponent
//
// ・3D空間に配置される看板型スプライト
// ・既定では Y 軸まわりにカメラを向く
// ・木、簡易LOD、エフェクトなど
//
// 描画時は GatherRenderItems() でカメラに合わせた姿勢をキューに登録する。
//======================================================================
class BillboardComponent : public VisualComponent
{
public:
    BillboardComponent(class Actor* a,
                       int drawOrder = 200,
                       VisualLayer layer = VisualLayer::Object3D);

    void GatherRenderItems(RenderQueue& out) override;
    bool GetCullingBounds(Cube& bounds) const override;

    // 画像用。TextBillboard は従来どおり照明・霧を使わない。
    void SetShading(BillboardShading shading) { mShading = shading; }
    void SetEnableFog(bool enabled) { mEnableFog = enabled; }

    // マスク有効時は加算合成より優先し、残った画素に深度を書き込む。
    void SetAlphaMask(bool enabled) { mAlphaMask = enabled; }

    void SetPivot(BillboardPivot pivot) { mPivot = pivot; }
    void SetLocalOffset(const Vector3& offset) { mLocalOffset = offset; }

    void SetScale(float s) { mScale = s; }
    float GetScale() const { return mScale; }

    void SetFacing(BillboardFacing facing) { mFacing = facing; }
    BillboardFacing GetFacing() const { return mFacing; }

    void SetYawOnly(bool v) { SetFacing(v ? BillboardFacing::YAxis : BillboardFacing::CameraFacing); }
    bool GetYawOnly() const { return mFacing == BillboardFacing::YAxis; }

protected:
    // 描画用の姿勢だけを求め、Actor や Collider の回転は変えない。
    Vector3 BillboardPosition() const;
    Matrix4 BillboardWorld(const Vector3& position, const Matrix4& invView) const;

private:
    BillboardPivot mPivot { BillboardPivot::Center };
    Vector3 mLocalOffset { Vector3::Zero };
    BillboardShading mShading { BillboardShading::Unlit };
    bool mAlphaMask { false };
    bool mEnableFog { false };
    float mScale { 1.0f };
    BillboardFacing mFacing { BillboardFacing::YAxis };
};

} // namespace toy
