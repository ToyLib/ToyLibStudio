#pragma once

#include "KitWorld/Prefab/Prefab.h"
#include "KitGameplay/Cooldown.h"
#include "KitCharacter/Actions/Combat/GuardAction.h"
#include <memory>
#include "KitCharacter/Combat/CharacterCombat.h"
#include "KitCharacter/Combat/LockOnController.h"
#include "KitCharacter/CharacterCreateInfo.h"
#include "ToyLib.h"

#include <array>
#include <functional>
#include <optional>
#include <map>
#include <string_view>
#include <vector>

namespace toy { struct InputState; class PointLightComponent; }
namespace toy::kit {
namespace runtime { class CharacterRuntime; class CombatHeal; class DodgeAction; class GuardAction; class ActionController; struct AbilityResource; }
namespace detail { class SceneCharacters; }

//=============================================================================
// Character
//  プレイヤーと NPC が共用するキャラクター本体。移動、アニメーション、当たり判定を扱う。
//  Control::Player で移動とカメラを生成し、enableLockOnCombat では索敵と対象選択も有効にする。
//  移動とカメラの入力は各コンポーネントが直接受け取る。
//=============================================================================
class Character : public Prefab
{
public:
    Character(toy::Application* app, const CharacterCreateInfo& desc);
    ~Character() override;
    const std::string& PlacementId() const { return mPlacementId; }
    const std::string& DefinitionId() const { return mDesc.definitionId; }

    //-------------------------------------------------------------------
    // キャラクターの操作
    //-------------------------------------------------------------------
    bool SetLightEnabled(std::string_view name, bool enabled);
    void SetVisible(bool visible) override;
    bool IsVisible() const { return mVisible; }
    void SetCollisionEnabled(bool enabled) override;

    // Agent を使わない個体では nullptr。旋回速度の単位は度/秒。
    toy::AgentMoveComponent* GetAgentMove() const { return mAgentMove; }
    float GetTurnSpeedDegPerSec() const { return mAgentMove ? mDesc.turnSpeedDegPerSec : 0.f; }
    void UseBehaviorMovement();
    void ApplyMovementInput(const toy::InputState& input);
    void  Jump();
    bool  IsGrounded() const;
    toy::GravityComponent* Gravity() { return mGravity; }
    const toy::GravityComponent* Gravity() const { return mGravity; }
    float GetVerticalVelocity() const;
    bool  IsMoving() const;
    // クリップごとの正規化接地時刻。音源の選択は接地時だけ呼び出す。
    using FootstepSelector = std::function<std::string(const Vector3&, int)>;
    void SetFootstepContacts(std::map<int, std::array<float, 2>> contacts, FootstepSelector select = {});
    void SetFootstepLoop(bool loop);
    void StopFootsteps();
    // NPC の水平歩行。壁や移動制限で進めない場合は未到着を返す。
    void SetStageCenter(Vector3 center) { mStageCenter = center; }
    const Vector3& StageCenter() const { return mStageCenter; }
    bool WalkToward(const Vector3& destination, float speed, float dt);

    // 操作の許可を切り替える。許可しても撃破・ヒットストップ・ノックバック中は IsMovable() が false になる。
    void SetMovable(bool movable) { mMovable = movable; }
    bool IsMovable() const { return mMovable && !IsDefeated() && !IsHitStopping() && !mCombat.IsKnockedBack(); }

    void StartHitStop(float duration);
    bool IsHitStopping() const { return mCombat.IsHitStopping(); }
    void StartKnockback(Vector3 direction, float distance, float duration)
    {
        mCombat.StartKnockback(direction, distance, duration);
    }

    void PlayAnimation(int clipIndex, toy::AnimFlags flags = toy::AnimFlags::None) override;
    void CrossFadeAnimation(int clipIndex, float blendDuration,
                            toy::AnimFlags flags = toy::AnimFlags::None) override;
    // 戻り先を省略すると元のループに戻り、-1 を指定すると最後の姿勢を保つ。
    // 入りと戻りで異なる長さの補間を使う場合は OnceOptions に秒数を指定する。
    void PlayAnimationOnce(int clipIndex, toy::OnceOptions options, toy::AnimFlags flags = toy::AnimFlags::None);
    void PlayAnimationOnce(int clipIndex, int returnClipIndex, toy::AnimFlags flags = toy::AnimFlags::None);
    void PlayAnimationOnce(int clipIndex, toy::AnimFlags flags = toy::AnimFlags::None);
    const toy::AnimationPlayer* MotionPlayer() const;
    bool IsPlayingAnimationOnce() const;
    bool IsGuarding() const { return !mGuard.expired(); }
    std::optional<runtime::GuardProgress> InspectGuard() const;
    bool IsDodging() const { return mDodgeOwner != nullptr; }
    void SetAnimationSpeed(float rate);
    // 会話ショット中に待機へ切り替えず、指定された演技だけを進める。
    void SetDialogueMotionEnabled(bool enabled) { mDialogueMotionEnabled = enabled; }
    void UpdatePausedIdle(float dt) override;
    std::optional<Vector3> FindMarkerWorldPosition(const std::string& id) const override;
    // AnimFlags::Trail を付けて再生したときの残像の見た目
    void SetTrailStyle(const toy::TrailStyle& style);

    // 作品固有の個体値。未設定と明示した 0 を区別する。
    std::optional<int> GetInt(const std::string& key) const
    {
        return mDesc.parameters.GetInt(key);
    }
    void SetInt(const std::string& key, int value);
    // 技・HUD と同じ個体のリソースを参照する。回復時は実際の増加量を返す。
    std::weak_ptr<const runtime::AbilityResource> Resource(const std::string& id) const
    {
        if (auto it = mResources.find(id); it != mResources.end())
        {
            return it->second;
        }
        return {};
    }
    double RestoreResource(const std::string& id, float amount);
    void BindStatus(CharacterStatusRules rules);
    std::optional<CharacterStatus> GetStatus() const;

    // 個体ごとに作品の受信処理を指定する。未登録なら HP を変更しない。
    using HitReceiver = std::function<void(Character& body, const IntParameters& hit)>;
    void SetHitReceiver(HitReceiver receiver);
    void ReceiveHit(const IntParameters& hit) override;
    TargetHandle GetDamageSource() const override { return GetTargetHandle(); }
    // 足元を基準とする円柱内の対象。検索後の退場に備えてハンドルで返す。
    std::vector<TargetHandle> AreaTargets(Vector3 center, float radius, float height, bool allies) const;
    void DealAreaHit(Character& target, Vector3 center, int damage);
    bool IsPlayerTeamBody() const;
    bool IsEnemyTeamBody() const;
    void ReceiveColliderHit(const toy::ColliderComponent& hurtbox, const toy::ColliderComponent& hitbox) override;
    Signal<GuardedEvent>& OnGuarded() { return mOnGuarded; }
    Signal<std::optional<CharacterStatus>>& OnStatusChanged() { return mOnStatusChanged; }
    Signal<bool>& OnVisibilityChanged() { return mOnVisibilityChanged; }
    Signal<DamageEvent>& OnDamaged() { return mOnDamaged; }
    Signal<AttackHitEvent>& OnAttackHit() { return mOnAttackHit; }
    Signal<AttackActiveEvent>& OnAttackActive() { return mOnAttackActive; }
    bool IsDefeated() const override;
    toy::Knockback GetAttackKnockback() const { return mDesc.knockback; }

    // 近接攻撃用コライダーの有効/無効切り替え（攻撃モーション中だけ true にする想定）
    float MeleeReach(const toy::ColliderComponent* target) const;
    bool PlayAttack(int clipIndex, toy::OnceOptions options, AttackTiming timing,
                    toy::AnimFlags flags = toy::AnimFlags::None,
                    const toy::ColliderComponent* target = nullptr);
    bool PlayAttack(int clipIndex, int returnClipIndex, AttackTiming timing,
                    toy::AnimFlags flags = toy::AnimFlags::None,
                    const toy::ColliderComponent* target = nullptr);
    Vector3 AttackApproachOffset() const { return IsAttacking() ? mCombat.ApproachOffset() : Vector3::Zero; }
    std::uint64_t AttackId() const { return mCombat.AttackId(); }
    bool IsAttacking() const { return mCombat.IsAttacking(); }
    void CancelAttack();
    void SetAttackColliderActive(bool active, std::optional<toy::Knockback> knockback = {});
    bool IsAttackColliderActive() const;
    std::span<toy::ColliderComponent* const> Hurtboxes() const { return mHurtboxes; }
    std::span<toy::ColliderComponent* const> Hitboxes() const { return mHitboxes; }

    // ロックオン戦闘（L1/R1/B 相当）
    // 現在のロックを優先し、未選択なら範囲内の候補を初回選択ルールで選ぶ。
    bool TryLockOnTarget();
    void SelectNextTarget();
    void SelectPrevTarget();
    void ReleaseTarget();
    // 操作は上記の Character API に限定し、観測側には読み取りと購読だけを許す。
    const LockOnController* GetLockOnController() const { return mLockOn ? &*mLockOn : nullptr; }

    bool IsTargetLocked() const { return GetLockedTarget() != nullptr; }

    // 取得した本体 Collider はその場でのみ使用する。
    const toy::ColliderComponent* GetLockedTarget() const
    {
        return mLockOn ? mLockOn->LockedCollider() : nullptr;
    }

    // 初回の状態確定時とロック状態が変わったときに通知する。カメラの切り替えは購読側で行う。
    Signal<PlayModeEvent>& OnPlayModeChanged() { return mOnPlayModeChanged; }

    // シーン側でカメラを管理する場合も、操作モードの通知は維持する。
    void SetAutoCamera(bool enabled) { mAutoCamera = enabled; }
    bool AutoCameraEnabled() const { return mAutoCamera; }

    // カメラの切り替えに使う参照。各コンポーネントは本体の Actor が所有する。
    toy::OrbitCameraComponent*  GetOrbitCamera()  const { return mOrbitCamera; }
    toy::FollowCameraComponent* GetFollowCamera() const { return mFollowCamera; }

protected:
    void OnUpdate(float deltaTime) override;

private:
    std::map<std::string, toy::PointLightComponent*, std::less<>> mLights;
    void SetupPresentation(const CharacterCreateInfo& desc);
    void UpdatePresentation();
    void SetupMesh(const CharacterCreateInfo& desc);
    void SetupCollider(const CharacterCreateInfo& desc);
    bool IsInvulnerableDuringAttack() const;
    void SetupCombatBoxes(const CharacterCreateInfo& desc);
    void UpdateHitboxes(int clip, float progress, bool active);
    void SetupGravity(const CharacterCreateInfo& desc);
    void SetupMove();
    void SetupCamera(const CharacterCreateInfo& desc);

    std::optional<DamageEvent> DispatchHit(const AttackReceivedEvent& hit, const Vector3& hitDirection,
                                           TargetHandle attacker = {}, toy::Knockback knockback = {false});
    friend class detail::CharacterCombat;
    friend class runtime::GuardAction;
    friend class runtime::CombatHeal;
    std::weak_ptr<runtime::GuardProgress> mGuard;
    Signal<GuardedEvent> mOnGuarded;
    void StopMovementInput();
    void RestoreMovementInput();
    friend class runtime::DodgeAction;
    friend class runtime::ActionController;
    void BeginDodge(const runtime::DodgeAction* owner);
    void EndDodge(float cooldown);
    const runtime::DodgeAction* mDodgeOwner{};
    bool mDodgeProtected{};
    Cooldown mDodgeCooldown{};
    void StopAttacking() override;
    bool MoveUntilWall(Vector3 step);
    void HandleCollision(const CollisionEvent& event);

    void UpdateMode();
    void UpdateMovableRecovery();

    friend class detail::SceneCharacters;
    std::string mPlacementId;
    CharacterCreateInfo mDesc;
    bool mVisible{true};
    bool mDialogueMotionEnabled{};

    toy::SkeletalMeshComponent* mMesh{};
    toy::ColliderComponent*     mCollider{};
    std::vector<toy::ColliderComponent*> mHurtboxes;
    std::vector<toy::ColliderComponent*> mHitboxes;
    toy::GravityComponent*      mGravity{};

    toy::AgentMoveComponent* mAgentMove{};
    toy::DirMoveComponent*   mDirMove{};
    toy::OrbitMoveComponent* mOrbitMove{};
    toy::MoveComponent*      mActiveMove{};

    toy::OrbitCameraComponent*  mOrbitCamera{};
    toy::FollowCameraComponent* mFollowCamera{};


    std::optional<LockOnController> mLockOn;
    detail::CharacterCombat mCombat;
    Vector3 mStageCenter{};
    bool     mMovable{true};

    bool mAutoCamera{true};
    Signal<PlayModeEvent> mOnPlayModeChanged;
    bool                  mWasLocked{};
    bool                  mPlayModeEventEmitted{}; // 初回は値に関わらず必ず1回通知する

    friend class runtime::CharacterRuntime;
    std::map<std::string, std::weak_ptr<runtime::AbilityResource>> mResources;
    void RefreshStatus();
    CharacterStatusRules mStatus;
    HitReceiver mReceiveHit;
    toy::SoundComponent* mFootstepSound{};
    std::optional<Vector3> mFootstepPosition;
    std::map<int, std::array<float, 2>> mFootstepContacts;
    FootstepSelector mSelectFootstep;
    int mFootstepClip{-1};
    float mFootstepTime{};
    Signal<std::optional<CharacterStatus>> mOnStatusChanged;
    Signal<bool> mOnVisibilityChanged;
    Signal<DamageEvent> mOnDamaged;
    Signal<AttackHitEvent> mOnAttackHit;
    Signal<AttackActiveEvent> mOnAttackActive;
    // 攻撃側が区間ごとの被弾個体を保持する。接触が途切れても同一区間では再命中しない。
    std::vector<uint64_t> mHitTargets;
    const HitWindow* mActiveWindow{};
    std::vector<toy::ColliderComponent*> mPreviousHitboxes;
    std::vector<toy::ColliderComponent*> mCurrentHitboxes;
};

} // namespace toy::kit
