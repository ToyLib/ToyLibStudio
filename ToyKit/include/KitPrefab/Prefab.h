#pragma once

#include "KitPrefab/TargetHandle.h"
#include "KitEvent/Signal.h"
#include "KitEvent/Events.h"
#include "KitEvent/EventTriggerComponent.h"
#include "Utils/MathUtil.h"
#include "Physics/ColliderFlags.h"
#include "Animation/AnimFlags.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>

namespace toy {
class Application;
class Actor;
class ActorHandle;
class ColliderComponent;
class GravityComponent;
class GroundConformSpriteComponent;
class SensorComponent;
struct ViewQueryHit;
class SkeletalMeshComponent;
} // namespace toy

namespace toy::kit {

namespace detail { class PrefabActorAdapter; }

enum class LifecycleState { Spawning, Active, Exiting, Dying, Downed, Despawning, Despawned };

struct LifecycleDesc
{
    float spawnFadeSec    { 0.0f };
    float despawnDelaySec { 0.0f }; // 死亡クリップ終了後の静止時間
    float despawnFadeSec  { 0.0f };
};

class Prefab;
struct LifecycleEvent { Prefab& body; };

//=============================================================================
// Prefab
//  Character、StaticObject、Projectile に共通する本体の操作と生存状態を管理する。
//  接触や接地の変化は Signal で通知する。ダメージや撃破の扱いは派生クラスが決める。
//=============================================================================
class Prefab
{
public:
    EventTriggerComponent* CreateEventTrigger(EventBus& bus, EventTriggerComponent::Desc desc);
    virtual ~Prefab();

    enum class TargetMarker { None, Candidate, Locked };
    TargetMarker GetTargetMarker() const { return mTargetMarker; }

    // 従来の直接生成は Active のまま。Spawn は新規生成直後に一度だけ呼ぶ。
    void Spawn(const LifecycleDesc& desc = {});
    void BeginDying(bool despawnOnDeath = true); // 最後の姿勢で停止する死亡クリップを開始してから呼ぶ
    void BeginStageExit(float fadeSec);
    bool IsExiting() const { return mLifecycleState == LifecycleState::Exiting; }
    bool IsStageExit() const { return mStageExit; }
    void Despawn();    // 死亡を伴わない退場にも使用可能
    LifecycleState GetLifecycleState() const { return mLifecycleState; }
    bool IsActive() const { return mLifecycleState == LifecycleState::Active; }
    bool IsDespawned() const { return mLifecycleState == LifecycleState::Despawned; }

    // 所有側が個体を回収できるかを表す。退場通知のコールバック内での自己破棄は避ける。
    bool CanCollect() const { return mCanCollect; }
    Signal<LifecycleEvent>& OnSpawned() { return mOnSpawned; }
    Signal<LifecycleEvent>& OnDespawnStarted() { return mOnDespawnStarted; }
    Signal<LifecycleEvent>& OnDespawned() { return mOnDespawned; }

    // Collider のアドレスが再利用されても、発射時の相手と区別する。
    toy::ActorHandle GetActorHandle() const;
    TargetHandle GetTargetHandle() const { return TargetHandle(mTargetSlot); }
    // 近接攻撃は本人、飛び道具は発射者。発生源が不明なら空。
    virtual TargetHandle GetDamageSource() const { return {}; }
    const toy::ColliderComponent* GetBodyCollider() const;
    static uint64_t TargetId(const toy::ColliderComponent* collider);

    Prefab(const Prefab&)            = delete;
    Prefab& operator=(const Prefab&) = delete;

    //-------------------------------------------------------------------
    // Interface（共通分）
    //-------------------------------------------------------------------
    void              SetPosition(const Vector3& pos);
    const Vector3&    GetPosition() const;
    void SetPositionBoundsXZ(const Vector3& min, const Vector3& max);

    void              SetRotation(const Quaternion& rot);
    const Quaternion& GetRotation() const;

    void  SetScale(float scale);
    float GetScale() const;
    // Actor の変換を直接使い、同フレームの位置・向きの変更も反映する。
    Vector3 LocalToWorldPoint(const Vector3& p) const
    {
        return GetPosition() + Vector3::Transform(p * GetScale(), GetRotation());
    }
    virtual std::optional<Vector3> FindMarkerWorldPosition(const std::string&) const { return std::nullopt; }

    const Matrix4&    GetWorldTransform() const;
    Vector3           GetForward() const;

    virtual void SetVisible(bool visible)          = 0;
    virtual void SetCollisionEnabled(bool enabled) = 0;

    // クリップ番号の意味づけ（何番が何のモーションか）はゲーム側が知っている。
    // アニメーションを持たない Prefab（StaticObject 等）は何もしない実装でよい。
    virtual void PlayAnimation(int clipIndex, toy::AnimFlags flags = toy::AnimFlags::None) = 0;

    // 通常の Actor 更新が止まっている間、演出の参加者だけ待機姿勢を進める。
    virtual void UpdatePausedIdle(float /*dt*/) {}

    // 現在再生中のクリップから clipIndex へ blendDuration 秒かけてブレンドする。
    // 「from」は Prefab 側が自分の再生中クリップから自動で拾う。
    virtual void CrossFadeAnimation(int clipIndex, float blendDuration,
                                    toy::AnimFlags flags = toy::AnimFlags::None) = 0;

    // 直接命中を通知する。効果の解釈は受け手に委ねる。
    virtual void ReceiveHit(const IntParameters&) {}

    // 撃破済みかどうか。HP等の概念を持たない Prefab は既定で false のまま。
    virtual bool IsDefeated() const { return false; }

    //-------------------------------------------------------------------
    // Signal
    //-------------------------------------------------------------------
    // 接触の有無とは別に、攻撃対象として確定したときだけ通知する。
    Signal<AttackReceivedEvent>& OnAttackReceived() { return mOnAttackReceived; }
    Signal<CollisionEvent>& OnCollision() { return mOnCollision; }
    Signal<GroundedEvent>&  OnGrounded()  { return mOnGrounded; }

    bool HasSensor() const { return mSensor != nullptr; }

    // 視界とフィルターの条件に合う検出結果があるかを返す。requireLOS が有効なら遮蔽も考慮する。
    // センサー未設定時は false。検出した相手の選択は行動側で行う。
    bool HasSensorHit() const;
    // 最新の検知結果に target の有効なコライダーが含まれるか。未設定なら false。
    bool CanSee(const Prefab& target) const;

    // 生成後に一度呼ぶと、F5 のデバッグ線に視界と近距離検知範囲を含める。
    void EnableSensorDebugLines();

protected:
    explicit Prefab(toy::Application* app);
    void TrackLifecycleMesh(toy::SkeletalMeshComponent* mesh) { mLifecycleMesh = mesh; }
    virtual void SetNameBoardVisible(bool) {}
    virtual void StopAttacking() {}
    // 攻撃側と受け手のどちらで接触を処理しても、確定した一組だけを渡す。
    static void DeliverHit(const toy::ColliderComponent& hurtbox, const toy::ColliderComponent& hitbox);
    virtual void ReceiveColliderHit(const AttackReceivedEvent& hit, const toy::ColliderComponent& hitbox);
    static Prefab* FromActor(toy::Actor* actor);

    toy::Application* GetApp()   const { return mApp; }
    toy::Actor*        GetActor() const { return mActor; }

    // 派生Prefabが自分のコライダー/重力コンポーネントを登録する。
    // 登録すると毎フレーム Signal 検出の対象になる。
    void TrackCollider(toy::ColliderComponent* collider) { mCollider = collider; }
    void TrackGravity(toy::GravityComponent* gravity)    { mGravity  = gravity;  }

    //---------------------------------------------------------------
    // ロックオン候補/ロック中の足元スプライトを表示する
    // ※ 呼ぶ前に TrackCollider() 済みであること。空文字なら該当スプライトは作らない。
    void SetupTargetSprites(const std::string& candidateTex,
                            const std::string& lockedTex = "",
                            bool fitToGroundPlane = true);

    // 視界センサーを追加する（任意。索敵/視認判定に使う）。
    // filter に一致するコライダーが fovDeg/maxDist 以内にあれば
    // HasSensorHit() が true になる。requireLOS=true なら losBlock相当の壁
    // 等に遮られている場合は検出しない（既定 false ＝壁越しでも検出する）。
    void SetupSensor(float fovDeg, float maxDist, toy::ColliderFilter filter, bool requireLOS = false,
                     float nearDist = 4.0f);
    // 未設定なら空。次のセンサー更新をまたいで保持しない。
    std::span<const toy::ViewQueryHit> GetSensorHits() const;

    // 派生Prefab固有の毎フレーム処理（必要なものだけ override）
    virtual void OnUpdate(float /*deltaTime*/) {}

private:
    friend struct TargetSelector;
    friend class LockOnController;
    friend class detail::PrefabActorAdapter;

    // 内部の Actor アダプタから毎フレーム呼ばれる
    void TickFromActor(float deltaTime);

    void DetectCollisionEvents();
    void DetectGroundedEvent();

    void SetTargetMarker(const Prefab& observer, TargetMarker marker);
    void ClearTargetMarker();
    void UpdateTargetSprites();

    toy::GroundConformSpriteComponent* CreateTargetSprite(const std::string& texPath, bool fitToGroundPlane);

    void UpdateLifecycle(float deltaTime);
    void FinishSpawn();
    void FinishDespawn();
    LifecycleDesc mLifecycle;
    LifecycleState mLifecycleState { LifecycleState::Active };
    float mLifecycleTime           { 0.0f };
    float mFadeStartOpacity        { 1.0f };
    bool mStageExit = false;
    bool mDespawnOnDeath           { true };
    bool mSpawnCalled              { false };
    bool mCanCollect               { false };
    std::shared_ptr<TargetHandle::Slot> mTargetSlot;
    toy::SkeletalMeshComponent* mLifecycleMesh { nullptr };
    Signal<LifecycleEvent> mOnSpawned, mOnDespawnStarted, mOnDespawned;

    toy::Application* mApp    { nullptr };
    toy::Actor*        mActor { nullptr };

    toy::ColliderComponent* mCollider { nullptr };
    toy::GravityComponent*  mGravity  { nullptr };
    toy::SensorComponent*   mSensor   { nullptr };

    Signal<AttackReceivedEvent> mOnAttackReceived;
    Signal<CollisionEvent> mOnCollision;
    Signal<GroundedEvent>  mOnGrounded;

    bool mWasGrounded { false };

    // 操作キャラ交代後に前の観測者が新しいマークを消さないようにする。
    TargetHandle mMarkerOwner;
    TargetMarker mTargetMarker { TargetMarker::None };
    toy::GroundConformSpriteComponent* mCandidateSprite { nullptr };
    toy::GroundConformSpriteComponent* mLockedSprite    { nullptr };
};

} // namespace toy::kit
