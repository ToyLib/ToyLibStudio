#pragma once

#include "KitObject/EffectActorRuntime.h"
#include "KitPrefab/Prefab.h"
#include "KitProjectile/ProjectileCreateInfo.h"
#include "KitProjectile/ProjectileMotion.h"
#include "ToyLib.h"

namespace toy::kit {

//=============================================================================
// Projectile
//  パーティクルと点光源の表示、経過時間、任意の当たり判定を管理する。
//  軌道は UpdateMotion() または独自の SetPosition() で指定し、IsExpired() を確認して回収する。
//=============================================================================
class Projectile : public Prefab
{
public:
    Projectile(toy::Application* app, const ProjectileCreateInfo& desc);
    ~Projectile() override = default;

    // 標準軌道を使う場合だけ生成直後に設定し、所有者が毎フレーム UpdateMotion を呼ぶ。
    void StartMotion(Vector3 direction, ProjectileMotionDesc desc, const ColliderComponent* target = nullptr,
                     ProjectileBehavior behavior = {});
    void UpdateMotion(float dt, const ColliderComponent* lockedTarget = nullptr);

    // 発射者をダメージの発生元として記録する。発射者の寿命は延長しない。
    void SetShooter(const Prefab& shooter) { mShooter = shooter.GetTargetHandle(); }
    TargetHandle GetDamageSource() const override { return mShooter; }

    //-------------------------------------------------------------------
    // 表示と衝突判定の切り替え
    //-------------------------------------------------------------------
    // true: パーティクル再生 + ライト点灯 / false: 停止 + 消灯
    void SetVisible(bool visible) override;

    // 当たり判定を持たない（colliderHalfSize が 0）場合は何もしない
    void SetCollisionEnabled(bool enabled) override;

    // 相手チームの被弾判定（撃破済みは除く）か、壁に当たったか。
    // 当たった時点で当たり判定は無効になる。回収は Game Logic が行う。
    bool HasHit()          const { return mHit; }
    bool HasHitHurtbox() const { return mHitHurtbox; }
    // 既存の呼び出し用。Character 以外の被弾判定も含む。
    bool HasHitCharacter() const { return HasHitHurtbox(); }

    // クリップアニメーションを持たないため何もしない
    void PlayAnimation(int /*clipIndex*/, toy::AnimFlags /*flags*/ = toy::AnimFlags::None) override {}
    void CrossFadeAnimation(int /*clipIndex*/, float /*blendDuration*/,
                            toy::AnimFlags /*flags*/ = toy::AnimFlags::None) override {}

    //-------------------------------------------------------------------
    // 寿命
    //-------------------------------------------------------------------
    float GetElapsed() const { return mElapsed; }
    bool  IsExpired()  const { return mElapsed >= mLifeTime; }

protected:
    void OnUpdate(float deltaTime) override;

private:
    friend class ProjectileGroup;
    bool mGrouped = false;
    std::optional<Vector3> mGroupStep;
    toy::AgentMoveComponent* mMove { nullptr };
    std::optional<ProjectileMotion> mMotion;
    TargetHandle mShooter;
    void HandleCollision(const CollisionEvent& event);

    EffectAttachment mEffect;
    toy::ColliderComponent*   mHitbox   { nullptr };

    // 生成直後はワールド変換が未確定のため、最初の更新で当たり判定を有効にする
    bool mCollisionRequested { true };
    bool mHit                { false };
    bool mHitHurtbox       { false };

    float   mLifeTime   { 1.0f };
    float   mElapsed    { 0.0f };
};

} // namespace toy::kit
