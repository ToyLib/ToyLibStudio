#include "Physics/ColliderComponent.h"
#include "Engine/Core/Actor.h"
#include "Physics/BoundingVolumeComponent.h"
#include "Engine/Core/Application.h"
#include "Physics/PhysWorld.h"
#include "Render/IRenderer.h"

#include <algorithm>

namespace toy {

//------------------------------------------------------------------------------
// コンストラクタ
//------------------------------------------------------------------------------
// ・自分用の BoundingVolumeComponent を自動で生成して Actor に付与。
// ・PhysWorld に自分自身を登録し、衝突判定の対象にする。
//------------------------------------------------------------------------------
ColliderComponent::ColliderComponent(Actor* a)
    : Component(a)
{
    // 当たり判定形状（AABB/OBB/Polygon）を持つコンポーネントを自動生成
    mBoundingVolume = std::make_unique<BoundingVolumeComponent>(a);
    
    // 物理ワールドへ登録
    GetOwner()->GetApp()->GetPhysWorld()->AddCollider(this);
}

//------------------------------------------------------------------------------
// デストラクタ
//------------------------------------------------------------------------------
// ・PhysWorld から自分を除外。
//------------------------------------------------------------------------------
ColliderComponent::~ColliderComponent()
{
    GetOwner()->GetApp()->GetPhysWorld()->RemoveCollider(this);
}

void ColliderComponent::UpdateDebugColor()
{
    const auto* renderer = GetOwner()->GetApp()->GetRenderer();
    if (!renderer)
    {
        return; // 描画初期化前はデバッグ色を設定しない
    }
    mBoundingVolume->SetDebugColor(HasFlag(C_HITBOX) ? renderer->GetAttackColliderColor()
                                                     : renderer->GetOBBColor());
}

//------------------------------------------------------------------------------
// 境界は Collider と同時に破棄し、所有 Actor の姿勢変更だけを転送する。
void ColliderComponent::OnTransformChanged()
{
    if (mBoxWorldProvider)
    {
        RefreshBoxWorld();
        return;
    }
    mBoundingVolume->OnTransformChanged();
    if (HasFlag(C_GROUND))
    {
        mHandle.RefreshGround();
    }
}

void ColliderComponent::SetBoxWorldProvider(BoxWorldProvider provider)
{
    mBoxWorldProvider = std::move(provider);
    mBoxWorldValid = true;
    OnTransformChanged();
}

void ColliderComponent::RefreshBoxWorld()
{
    if (mBoxWorldProvider && mEnabled && IsAttached() && GetOwner()->GetState() != Actor::State::Dead)
    {
        Matrix4 world;
        mBoxWorldValid = mBoxWorldProvider(world) && mBoundingVolume->ApplyBoxWorld(world);
    }
}

bool ColliderComponent::GetEnabled() const
{
    return mEnabled && mBoxWorldValid && IsAttached() && GetOwner()->GetState() != Actor::State::Dead;
}

void ColliderComponent::Collided(ColliderComponent* other)
{
    const auto handle = other->GetHandle();
    if (std::none_of(mContacts.begin(), mContacts.end(),
                     [&](const auto& c) { return c.Id() == handle.Id(); }))
    {
        mContacts.push_back(handle);
    }
}

Vector3 ColliderComponent::GetCenterPosition() const
{
    Vector3 ret;
    if (!mBoundingVolume)
    {
        ret = Vector3::Zero;
        return ret;
    }
    auto bb = mBoundingVolume->GetWorldAABB();
    ret =  (bb.max + bb.min) * 0.5f;
    return ret;
}

} // namespace toy


