#pragma once
#include "Physics/ColliderRegistry.h"
#include "Graphics/Sprite/FootSpriteComponent.h"

#include <memory>

namespace toy {

//------------------------------------------------------------------------------
// GroundConformSpriteComponent
//  - FootSprite を “地面の起伏に沿う” メッシュに差し替えて描画する派生
//  - ジャンプ中でも地面に貼り付く（OwnerのYは無視して地面Yを取る）
//  - Terrain + Collider床 両対応（PhysWorld::HighestAt を使用）
//
// 注意：VertexArray は動的更新が無い前提なので、必要時に作り直す。
//------------------------------------------------------------------------------
class GroundConformSpriteComponent : public FootSpriteComponent
{
public:
    GroundConformSpriteComponent(class Actor* owner,
                                 int drawOrder = 10,
                                 VisualLayer layer = VisualLayer::Object3D);
    ~GroundConformSpriteComponent() override = default;

    // 分割数（2以上推奨）
    void SetGridDiv(int div) { mGridDiv = (div < 1) ? 1 : div; }

    // 中心の地面Yとの差をクランプ（ガタつき抑制）
    void SetMaxDeltaFromCenter(float v) { mMaxDeltaFromCenter = v; }

protected:
    void PreDraw() override;
    Matrix4 BuildWorldMatrix() const override; // GroundConformはIdentity

    // 新パス
    void GatherRenderItems(class RenderQueue& queue) override;
    void RebuildGridIfNeeded();
    float GridBaseY() const { return mBaseY; }

    virtual bool SampleGroundAtXZ(const Vector3& worldXZ, struct GroundHit& outHit) const;

    // 中心よりローカル +Z 側だけを伸ばす。原点と反対側の接地範囲は固定。
    float mForwardStretch{1.f};

    // 地面沿いメッシュ（VAO）
    std::shared_ptr<class VertexArray> mGridVAO;

private:
    // グリッド分割（1なら2x2頂点＝ただのQuad）
    int   mGridDiv{4};

    float mMaxDeltaFromCenter{0.6f};

    // 直近の中心地面
    bool  mHasBase{};
    float mBaseY{};

    // 前回の基準法線。傾斜に変化がない場合の再構築を避ける。
    Vector3 mPrevBaseNormal{Vector3::UnitY};

    // 再構築トリガ用キャッシュ
    Vector3 mPrevOwnerPos{};
    float   mPrevWidth{};
    float   mPrevYaw{};
    float   mPrevStretch{1.f};
    float   mPrevDepth{};
    int     mPrevDiv{-1};
    
    ColliderHandle mPrevGroundCol;
    float mPrevBaseY{};
};

} // namespace toy
