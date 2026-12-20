#include "Graphics/VisualComponent.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"
#include "Physics/BoundingVolumeComponent.h"
#include "Physics/ColliderComponent.h"
#include "Render/LightingManager.h"

namespace toy {

VisualComponent::VisualComponent(Actor* owner, int drawOrder, VisualLayer layer)
    : Component(owner)
    , mLayer(layer)          // 描画レイヤー
    , mDrawOrder(drawOrder)  // レイヤー内の描画順
{
    // ------------------------------------------------------------
    // 描画項目の収集対象として登録する。破棄時にはレンダラーから同じ参照を外す。
    auto renderer = GetOwner()->GetApp()->GetRenderer();
    renderer->AddVisualComp(this);

    // ライティングマネージャーを取得（描画時に使う）
    mLightingManager = renderer->GetLightingManager();

    // デフォルトの頂点配列（スプライト用クアッド）
    //   - Particle, Sprite, Overlay などが共通して使う
    mVertexArray = renderer->GetSpriteQuad();
}

bool VisualComponent::GetCullingBounds(Cube& bounds) const
{
    auto* owner = GetOwner();
    auto* collider = owner ? owner->GetComponent<ColliderComponent>() : nullptr;
    auto* volume = collider ? collider->GetBoundingVolume() : (owner ? owner->GetComponent<BoundingVolumeComponent>() : nullptr);
    if (!volume)
    {
        return false;
    }
    bounds = volume->GetWorldAABB();
    return true;
}

VisualComponent::~VisualComponent()
{
    // ------------------------------------------------------------
    // Renderer から登録解除
    //   インスタンス破棄時にきちんと削除しておかないと、
    //   次フレームの描画ループで不正アクセスになる。
    // ------------------------------------------------------------
    auto renderer = GetOwner()->GetApp()->GetRenderer();
    renderer->RemoveVisualComp(this);
}


} // namespace toy
