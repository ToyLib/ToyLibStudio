#include "Engine/Core/Application.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Component.h"

#include <algorithm>
#include <memory>

namespace toy {

//=============================================================================
// Lifecycle
//=============================================================================

//-------------------------------------------------------------
// コンストラクタ
//-------------------------------------------------------------
Actor::Actor(Application* a)
    : mApp(a)
{
}

//-------------------------------------------------------------
// デストラクタ
//-------------------------------------------------------------
Actor::~Actor()
{
    mHandleSlot.reset();
}

ActorHandle Actor::GetHandle()
{
    if (mStatus == State::Dead)
    {
        return {};
    }
    // 最初の取得時にだけ参照先を用意する。同じ Actor のハンドルはこの参照先を共有する。
    if (!mHandleSlot)
    {
        mHandleSlot = std::make_shared<ActorHandle::Slot>(ActorHandle::Slot{this});
    }
    return ActorHandle(mHandleSlot);
}

Actor* ActorHandle::Resolve() const
{
    const auto slot = mSlot.lock();
    return slot ? slot->actor : nullptr;
}

void Actor::ComputeWorldTransform()
{
    if (!mTransform.Recompute())
    {
        return;
    }
    // Component にワールド更新を通知
    mComponents.Visit([this](Component& comp) {
        if (mStatus != State::Dead)
        {
            comp.OnTransformChanged();
        }
        return mStatus != State::Dead;
    });
}

//=============================================================================
// Update
//=============================================================================

//-------------------------------------------------------------
// 毎フレーム更新
//-------------------------------------------------------------
void Actor::DispatchUpdate(float deltaTime)
{
    if (mStatus != State::Active)
    {
        return;
    }

    // 派生 Actor の処理
    OnUpdate(deltaTime);
    if (mStatus != State::Active)
    {
        return;
    }

    // Component の更新
    mComponents.Visit([&](Component& comp) {
        if (comp.IsTickEnabled())
        {
            comp.OnUpdate(deltaTime);
        }
        return mStatus == State::Active;
    });
    if (mStatus == State::Dead)
    {
        return;
    }

    // Transform の確定（必要な場合のみ）
    ComputeWorldTransform();
}

void Actor::DispatchInput(const InputState& state)
{
    if (mStatus != State::Active)
    {
        return;
    }
    mComponents.Visit([&](Component& comp) {
        if (comp.IsTickEnabled())
        {
            comp.OnInput(state);
        }
        return mStatus == State::Active;
    });
    if (mStatus == State::Active)
    {
        OnInput(state);
    }
}

void Actor::RemoveComponent(Component* component)
{
    mComponents.Remove(component);
}

//=============================================================================
// Orientation helpers
//=============================================================================

//-------------------------------------------------------------
// Forward ベクトルを指定して回転を設定（Yaw のみ）
//-------------------------------------------------------------
void Actor::SetForward(const Vector3& dir)
{
    // Y 成分を無視して XZ 平面に投影
    Vector3 flatDir(dir.x, 0.0f, dir.z);

    if (flatDir.LengthSq() == 0.0f)
    {
        return;
    }

    flatDir = Vector3::Normalize(flatDir);

    // Z 前・X 右 前提で Yaw を算出
    float yaw = std::atan2(flatDir.x, flatDir.z);

    Quaternion rot =
        Quaternion::FromEulerDegrees(Vector3(0.0f, Math::ToDegrees(yaw), 0.0f));

    SetRotation(rot);
}

} // namespace toy
