//=============================================================================
// PhysWorld_Collision.cpp
//  Collider 管理 / ペア走査 / 衝突コールバック
//=============================================================================
#include "Physics/PhysWorld.h"
#include "Physics/GravityComponent.h"

#include "Physics/ColliderComponent.h"
#include "Engine/Core/Application.h"
#include "Engine/Core/Actor.h"
#include "CollisionDetection.h"

#include <algorithm>

namespace toy {

//=============================================================================
// 押し出しの優先度には、速度ではなく前回の記録からの位置差を使う。
// Actor::SetPosition による直接移動も対象にする。初回は比較できないため静止扱い。
//=============================================================================
void PhysWorld::UpdateMovementTracking()
{
    constexpr float kMoveEpsSq = 1e-6f;

    // 前フレームの判定結果をクリア（mLastActorPositions は履歴として残す）
    mIsMovingThisFrame.clear();

    for (auto* c : mRegistry.Items())
    {
        if (!c)
        {
            continue;
        }

        Actor* actor = c->GetOwner();
        if (!actor)
        {
            continue;
        }

        // 同じ Actor が複数 Collider を持つ場合は一度だけ判定する
        if (mIsMovingThisFrame.find(actor) != mIsMovingThisFrame.end())
        {
            continue;
        }

        const Vector3 pos = actor->GetPosition();

        bool moving = false;
        auto it = mLastActorPositions.find(actor);
        if (it != mLastActorPositions.end())
        {
            moving = (pos - it->second).LengthSq() > kMoveEpsSq;
        }

        mIsMovingThisFrame[actor] = moving;
        mLastActorPositions[actor] = pos;
    }
}

bool PhysWorld::IsActorMoving(const Actor* actor) const
{
    if (!actor)
    {
        return false;
    }

    auto it = mIsMovingThisFrame.find(actor);
    return it != mIsMovingThisFrame.end() && it->second;
}

//=============================================================================
// Collider 管理
//=============================================================================
ColliderComponent* ColliderHandle::Resolve() const
{
    const auto slot = mSlot.lock();
    return slot && slot->collider->GetEnabled() ? slot->collider : nullptr;
}

uint64_t ColliderHandle::Id() const
{
    const auto slot = mSlot.lock();
    return slot ? slot->id : 0;
}

void ColliderRegistry::Add(ColliderComponent* c)
{
    if (!c || Contains(c))
    {
        return;
    }
    auto slot = std::make_shared<ColliderHandle::Slot>(ColliderHandle::Slot{c, mNextId++, *this});
    mSlots.emplace(c, slot);
    c->mHandle = ColliderHandle(slot);
    mItems.push_back(c);
    if (c->HasFlag(C_GROUND))
    {
        RefreshGround(*slot);
    }
}

void ColliderHandle::RefreshGround() const
{
    if (auto slot = mSlot.lock())
    {
        slot->registry.RefreshGround(*slot);
    }
}

bool ColliderRegistry::Remove(ColliderComponent* c)
{
    auto it = mSlots.find(c);
    if (it == mSlots.end())
    {
        return false;
    }
    SetCells(*it->second, {});
    mSlots.erase(it);
    std::erase(mItems, c);
    return true;
}

void PhysWorld::AddCollider(ColliderComponent* c)
{
    // デストラクタで登録解除する所有ワールドだけが参照を保持する。
    if (c && c->GetOwner()->GetApp()->GetPhysWorld() == this)
    {
        mRegistry.Add(c);
    }
}

void PhysWorld::RemoveCollider(ColliderComponent* c)
{
    if (!mRegistry.Remove(c))
    {
        return;
    }
    Actor* owner = c->GetOwner();
    if (owner)
    {
        const bool stillReferenced = std::any_of(mRegistry.Items().begin(), mRegistry.Items().end(),
            [owner](const ColliderComponent* other) { return other && other->GetOwner() == owner; });

        if (!stillReferenced)
        {
            mLastActorPositions.erase(owner);
            mIsMovingThisFrame.erase(owner);
        }
    }
}

//=============================================================================
// 水平面では、既に解消した方向を二重に足さず、別の壁に対する不足分を補う。
void CollisionResolver::Consider(const ColliderComponent& a, const ColliderComponent& b, bool allowY)
{
    Vector3 push = CollisionDetection{}.ComputePushBackDirection(&a, &b, allowY);
    if (!allowY)
    {
        const float depthSq = push.LengthSq();
        const float previousSq = mPush.LengthSq();
        const float shared = Vector3::Dot(mPush, push);
        if (depthSq <= 1.e-10f || shared >= depthSq)
        {
            return;
        }
        if (shared >= previousSq)
        {
            // 新しい補正だけで両方から離れる場合、古い壁の横押しを残さない。
            mPush = push;
            return;
        }
        if (shared > 0.f)
        {
            // 斜めの継ぎ目では両法線への射影が侵入量と一致する最短の補正を使う。
            const float determinant = previousSq * depthSq - shared * shared;
            if (determinant > 1.e-6f * previousSq * depthSq)
            {
                mPush = (mPush * (depthSq * (previousSq - shared))
                       + push * (previousSq * (depthSq - shared))) * (1.f / determinant);
                return;
            }
        }
        mPush += push * (1.f - shared / depthSq);
        return;
    }
    if (push.LengthSq() > mLengthSq)
    {
        mPush = push;
        mLengthSq = push.LengthSq();
    }
}

bool CollisionResolver::Apply(Actor& actor) const
{
    if (mPush.LengthSq() == 0)
    {
        return false;
    }
    // 接触による水平補正も、通常移動と同じく急斜面を横切らせない。
    const auto goal = actor.GetPosition() + mPush;
    const auto next = mPush.y == 0.f ? GravityComponent::LimitTerrainMove(actor, goal) : goal;
    if ((next - actor.GetPosition()).LengthSq() == 0.f)
    {
        return false;
    }
    actor.SetPosition(next);
    return true;
}

void PhysWorld::ApplyRule(const CollisionRule& rule)
{
    const CollisionDetection detection;
    for (auto* a : mRegistry.Items())
    {
        if (!a->GetEnabled() || !rule.mover.Matches(a->GetFlags()))
        {
            continue;
        }
        auto* owner = a->GetOwner();
        if (rule.afterMovement)
        {
            owner->ComputeWorldTransform();
        }
        CollisionResolver resolver;
        for (auto* b : mRegistry.Items())
        {
            if (!b->GetEnabled() || !rule.target.Matches(b->GetFlags()) || owner == b->GetOwner())
            {
                continue;
            }
            ++mStats.candidates;
            if (!detection.JudgeWithRadius(a, b))
            {
                continue;
            }
            ++mStats.narrowTests;
            if (!detection.JudgeWithOBB(a, b))
            {
                continue;
            }
            ++mStats.contacts;
            a->Collided(b);
            b->Collided(a);
            if (rule.response == Response::Overlap || a->IsTrigger() || b->IsTrigger())
            {
                continue;
            }
            if (!IsActorMoving(owner) && IsActorMoving(b->GetOwner()))
            {
                continue;
            }
            resolver.Consider(*a, *b, rule.response == Response::PushXYZ);
        }
        if (resolver.Apply(*owner))
        {
            ++mStats.pushbacks;
            owner->ComputeWorldTransform();
        }
    }
}

void PhysWorld::Step()
{
    UpdateMovementTracking();
    for (auto* c : mRegistry.Items())
    {
        // AI が直接更新した座標を描画更新より先に OBB に反映する。
        c->GetOwner()->ComputeWorldTransform();
        c->ClearContacts();
        c->RefreshBoxWorld();
    }
    for (const auto& rule : mRules.Entries())
    {
        ApplyRule(rule);
    }
}

void PhysWorld::ResolveAfterMovement()
{
    for (const auto& rule : mRules.Entries())
    {
        if (rule.afterMovement)
        {
            ApplyRule(rule);
        }
    }
}

std::vector<PhysWorld::ColliderInfo> PhysWorld::InspectColliders() const
{
    std::vector<ColliderInfo> result;
    result.reserve(GetColliderCount());
    for (const auto* c : mRegistry.Items())
    {
        const auto& owner = *c->GetOwner();
        ColliderInfo info{c->GetHandle().Id(), owner.GetActorID(), typeid(owner),
                          c->GetFlags(), c->GetEnabled(), c->IsTrigger(), {}};
        for (const auto& contact : c->Contacts())
        {
            if (contact.Resolve())
            {
                info.contacts.push_back(contact.Id());
            }
        }
        result.push_back(std::move(info));
    }
    return result;
}

} // namespace toy
