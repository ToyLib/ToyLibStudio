#pragma once
#include "Engine/Core/ComponentCollection.h"

#include "Engine/Core/Transform.h"
#include <memory>
#include <string>
#include <vector>

namespace toy {

class Actor;

//=============================================================================
// ActorHandle
//  Actor の寿命を延ばさずにフレームをまたいで参照する。
//  使用時に Resolve() で生存を確認し、戻り値は次の回収処理をまたいで保持しない。
//=============================================================================
class ActorHandle
{
public:
    ActorHandle() = default;
    Actor* Resolve() const;

private:
    friend class Actor;
    struct Slot { Actor* actor; };
    explicit ActorHandle(const std::shared_ptr<Slot>& slot) : mSlot(slot) {}
    std::weak_ptr<Slot> mSlot;
};


//-------------------------------------------------------------
// Actor
//------------------------------------------------------------------------------
// ・ToyLib の基本単位（エンティティ）
// ・Component を保持し、Update / Input / Transform を制御する
// ・Transform は「位置・回転・スケール」を保持し、必要なタイミングで
//   WorldTransform（および RenderWorldTransform）を再計算する
//-------------------------------------------------------------
class Actor
{
public:
    //=========================================================================
    // State
    //=========================================================================
    enum class State
    {
        Active,   // 通常動作
        Paused,   // 更新停止
        Dead      // 削除予約
    };

    //=========================================================================
    // Lifecycle
    //=========================================================================
    Actor(class Application* a);
    virtual ~Actor();
    Actor(const Actor&) = delete;
    Actor& operator=(const Actor&) = delete;
    ActorHandle GetHandle();

    //=========================================================================
    // Update / Input
    //=========================================================================
protected:
    // Active の間、入力は Component → Actor、更新は Actor → Component の順に届く。
    // OnUpdate で停止・破棄を指定すると、その後の Component 更新は行われない。
    virtual void OnUpdate(float deltaTime) {}
    virtual void OnInput(const struct InputState& state) {}

public:
    // UI（Modal な UIScreen）が入力を占有中でも入力を受け取るか
    // ・デバッグ用 Actor など、会話中・メニュー中も効かせたいものだけ true にする
    void SetAlwaysReceiveInput(bool b) { mAlwaysReceiveInput = b; }
    bool GetAlwaysReceiveInput() const { return mAlwaysReceiveInput; }

    // 焚き火など、会話中にも動く環境演出専用の Actor に指定する。
    // Actor 全体に適用される。通常のポーズ中も更新する指定があればそちらを優先する。
    void SetEnvironmentEffect(bool enabled) { mEnvironmentEffect = enabled; }
    bool IsEnvironmentEffect() const { return mEnvironmentEffect; }

    // UI がゲームを一時停止している間も Update するか
    // ・デバッグ用 Actor など、停止中も動かしたいものだけ true にする
    void SetUpdateWhilePaused(bool b) { mUpdateWhilePaused = b; }
    bool GetUpdateWhilePaused() const { return mUpdateWhilePaused; }

    //=========================================================================
    // Transform (SRT)  ※保持しているのはワールド基準の値
    //=========================================================================
    const Vector3& GetPosition() const { return mTransform.Position(); }
    void SetPosition(const Vector3& pos) { mTransform.SetPosition(pos); }

    // Actor の中心をワールド座標の XZ 矩形内に保つ。
    void SetPositionBoundsXZ(const Vector3& min, const Vector3& max)
    {
        mTransform.SetPositionBoundsXZ(min, max);
    }

    float GetScale() const { return mTransform.Scale(); }
    void SetScale(float sc) { mTransform.SetScale(sc); }

    const Quaternion& GetRotation() const { return mTransform.Rotation(); }
    void SetRotation(const Quaternion& rot) { mTransform.SetRotation(rot); }

    // Forward/Right/Up
    const Vector3 GetForward() const { return Vector3::Transform(Vector3::UnitZ, mTransform.Rotation()); }
    const Vector3 GetRight()   const { return Vector3::Transform(Vector3::UnitX, mTransform.Rotation()); }
    const Vector3 GetUpward()  const { return Vector3::Transform(Vector3::UnitY, mTransform.Rotation()); }

    // Forward を直接セットする（内部で回転を調整）
    void SetForward(const Vector3& dir);

    //=========================================================================
    // World Transform (lazy recompute)
    //=========================================================================

    // ワールド行列の計算（dirty のときだけ実行）
    void ComputeWorldTransform();

    // ワールド行列取得（必要なら再計算）
    const Matrix4& GetWorldTransform()
    {
        ComputeWorldTransform();
        return mTransform.World();
    }

    //=========================================================================
    // Pose (Render only)
    //=========================================================================
    // ・描画用の姿勢（Pitch/Roll など）。物理には基本適用しない
    // ・RenderWorldTransform = Pose * WorldTransform
    void SetPoseRotation(const Quaternion& q) { mTransform.SetPose(q); }
    const Quaternion& GetPoseRotation() const { return mTransform.Pose(); }

    const Matrix4& GetRenderWorldTransform()
    {
        ComputeWorldTransform();
        return mTransform.RenderWorld();
    }

    //=========================================================================
    // State / Application
    //=========================================================================
    const State& GetState() const { return mStatus; }
    void SetState(const State& state)
    {
        // 破棄予約でハンドルが失効した個体を復活させない。
        if (mStatus == State::Dead)
        {
            return;
        }
        mStatus = state;
        if (state == State::Dead)
        {
            mHandleSlot.reset();
        }
    }

    class Application* GetApp() { return mApp; }
    const Application* GetApp() const { return mApp; }

    //=========================================================================
    // Component
    //=========================================================================
    void RemoveComponent(class Component* component);

    // Component 生成（Owner = this）
    template <typename T, typename... Args>
    T* CreateComponent(Args&&... args)
    {
        auto comp = std::make_unique<T>(this, std::forward<Args>(args)...);
        T* rawPtr = comp.get();
        mComponents.Add(std::move(comp));
        return rawPtr;
    }

    template <typename T>
    T* GetComponent() const { return mComponents.Find<T>(); }

    template <typename T>
    std::vector<T*> GetAllComponents() const { return mComponents.FindAll<T>(); }

    // Actor削除用
    void DestroyActor() { SetState(State::Dead); }
    
    //=========================================================================
    // ID
    //=========================================================================
    void SetActorID(const std::string& actorID) { mActorID = actorID; }
    std::string GetActorID() const { return mActorID; }

private:
    friend class ActorManager;
    friend class UIStack;
    friend class StandaloneActor;
    void DispatchInput(const InputState& state);
    void DispatchUpdate(float deltaTime);
    virtual bool UsesUIStack() const { return false; }
    virtual void OnViewportChanged() {}

    //=========================================================================
    // 所有する値とコンポーネント
    detail::Transform mTransform;
    class Application* mApp {};
    std::shared_ptr<ActorHandle::Slot> mHandleSlot;

    //=========================================================================
    // State / ID
    //=========================================================================
    enum State  mStatus  { State::Active };
    bool        mAlwaysReceiveInput { false };
    bool        mEnvironmentEffect  { false };
    bool        mUpdateWhilePaused  { false };
    std::string mActorID { "Unnamed Actor" };
    detail::ComponentCollection mComponents;
};

// シーンが直接所有し、独自の時間で進める背景や一時エフェクト用。
class StandaloneActor final : public Actor
{
public:
    using Actor::Actor;
    void Tick(float dt) { DispatchUpdate(dt); }
};

} // namespace toy
