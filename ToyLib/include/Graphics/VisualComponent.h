#pragma once

#include "Render/VisualLayer.h"
#include "Engine/Core/Component.h"
#include "Asset/Material/Texture.h"
#include <memory>

namespace toy {

class Shader;
class LightingManager;
class VertexArray;

struct RenderItem;
class RenderQueue;

//----------------------------------------------------------------------
// 描画に必要な形状・状態・パラメータを RenderQueue へ渡す基底クラス。
// 描画順の決定と描画コマンドの発行はレンダラーが担当する。
//----------------------------------------------------------------------
class VisualComponent : public Component
{
public:
    VisualComponent(class Actor* owner, int drawOrder, VisualLayer layer = VisualLayer::Effect3D);
    virtual ~VisualComponent();

    //========================
    // フレームの準備と描画項目の収集
    //========================
    // 遅延生成するリソースは転送を締め切る前に準備する。登録一覧を走査中のため、ここでは追加・解除しない。
    virtual void PrepareFrameResources() {}
    virtual void GatherRenderItems(RenderQueue& out) {}
    virtual void GatherShadowItems(RenderQueue& out) {} // 影を落とす描画要素だけが実装する。

    //========================
    // 共通状態
    //========================
    virtual void SetTexture(std::shared_ptr<class Texture> tex) { mTexture = tex; }
    std::shared_ptr<class Texture> GetTexture() const { return mTexture; }

    void SetVisible(bool v) { mIsVisible = v; }
    bool IsVisible() const { return mIsVisible; }

    // 描画時に自前のアルファへ掛ける倍率（UI 画面全体のフェード等で使う）
    // ・SpriteComponent / NineSliceSpriteComponent が対応
    void  SetAlphaMultiplier(float m) { mAlphaMultiplier = Math::Clamp(m, 0.0f, 1.0f); }
    float GetAlphaMultiplier() const  { return mAlphaMultiplier; }

    void SetBlendAdd(bool b) { mIsBlendAdd = b; }
    bool IsBlendAdd() const { return mIsBlendAdd; }

    void SetLayer(VisualLayer layer) { mLayer = layer; }
    VisualLayer GetLayer() const { return mLayer; }

    int  GetDrawOrder() const { return mDrawOrder + mOrderOffset; }
    void SetDrawOrder(int order) { mDrawOrder = order; }


    bool GetEnableShadow() const { return mEnableShadow; }
    void SetEnableShadow(const bool b) { mEnableShadow = b; }

    // 表示範囲が物理判定と異なる場合は派生側で上書きする。未確定なら false。
    virtual bool GetCullingBounds(struct Cube& bounds) const;
    void SetDisableFrustumCulling(bool b) { mDisableFrustumCulling = b; }
    bool GetDisableFrustumCulling() const { return mDisableFrustumCulling; }

protected:
    std::shared_ptr<class Texture>         mTexture;
    std::string mPipelineName; // GL のカスタム指定。空なら RenderItem から標準プログラムを選ぶ。
    
    std::shared_ptr<class LightingManager> mLightingManager;
    std::shared_ptr<class VertexArray>     mVertexArray;

    bool        mIsVisible { true };
    bool        mIsBlendAdd { false };
    float       mAlphaMultiplier { 1.0f };
    VisualLayer mLayer {};
    int         mDrawOrder {};
    friend class UIScreen;
    int mOrderOffset{};

    bool        mEnableShadow { false };
    bool        mDisableFrustumCulling { false };
};

} // namespace toy
