#pragma once

#include "Physics/Knockback.h"
#include "Engine/Core/Component.h"
#include "Physics/ColliderFlags.h"
#include "Asset/Geometry/Polygon.h"
#include "Physics/PhysWorld.h"

#include <vector>
#include <memory>

namespace toy {

//------------------------------------------------------------------------------
// ColliderComponent
//------------------------------------------------------------------------------
// ・Actor の衝突判定に使う形状、判定フラグ、接触結果を管理する。
// ・生成時に自動で BoundingVolumeComponent を追加し、PhysWorld へ登録する。
// ・mFlags によって「自分が何者か」をビットフラグで保持する。
// ・PhysWorld 側から Collided() が呼ばれ、フレーム中に衝突した相手リストを保持する。
//------------------------------------------------------------------------------
class ColliderComponent : public Component
{
public:
    ColliderComponent(class Actor* a);
    virtual ~ColliderComponent();
    
    //--------------------------------------------------------------------------
    // 自分のコライダーフラグの操作
    //--------------------------------------------------------------------------
    // フラグ操作
    //--------------------------------------------------------------------------
    void SetFlags(uint32_t flags)
    {
        const bool groundChanged = (mFlags ^ flags) & C_GROUND;
        mFlags = flags;
        if (groundChanged)
        {
            mHandle.RefreshGround();
        }
        UpdateDebugColor();
    }
    void AddFlag(uint32_t flag)            { SetFlags(mFlags | flag); }
    void RemoveFlag(uint32_t flag)         { SetFlags(mFlags & ~flag); }

    // 単一フラグ判定（C_PLAYER_TEAM など）
    bool HasFlag(uint32_t flag) const
    {
        return (mFlags & flag) != 0;
    }

    // 複数のうち「どれか1つ」
    bool HasAnyFlag(uint32_t mask) const
    {
        return (mFlags & mask) != 0;
    }

    // 複数すべて含む（TEAM | HURTBOX 等）
    bool HasAllFlags(uint32_t mask) const
    {
        return (mFlags & mask) == mask;
    }

    uint32_t GetFlags() const { return mFlags; }

    // 攻撃コライダー(C_HITBOX)が与えるダメージ量。フラグと同様、意味づけは
    // Game Logic側（衝突相手の TakeDamage 呼び出し側）が行う。
    void SetKnockback(Knockback value) { mKnockback = value; }
    Knockback GetKnockback() const { return mKnockback; }
    void SetDamage(int damage) { mDamage = damage; }
    int  GetDamage() const     { return mDamage; }

    //--------------------------------------------------------------------------
    // 衝突情報
    //--------------------------------------------------------------------------
    // PhysWorld から「このコライダーと当たったよ」と通知される。
    // ・同一相手は重複登録しない。
    void Collided(ColliderComponent* c);
    
    // 当フレーム中に衝突した相手一覧（PhysWorld が埋める）
    ColliderHandle GetHandle() const { return mHandle; }
    const std::vector<ColliderHandle>& Contacts() const { return mContacts; }
    void ClearContacts() { mContacts.clear(); }

    void OnTransformChanged() override;

    class BoundingVolumeComponent* GetBoundingVolume() const { return mBoundingVolume.get(); }
    
    // 無効化、取り外し、Actor の破棄予約を反映した判定可否
    bool GetEnabled() const;
    void SetEnabled(bool b) { mEnabled = b; }
    
    // レイを取得（レイコライダー用に派生クラスで override する）
    virtual Ray GetRay() const { return Ray(); }
    
    void SetIsTrigger(bool b) { mIsTrigger = b; }
    bool IsTrigger() const    { return mIsTrigger; }
    
    Vector3 GetCenterPosition() const;

private:
    // 攻撃判定はデバッグ表示で見分けられるように色を変える。
    void UpdateDebugColor();

    friend class ColliderRegistry;
    ColliderHandle mHandle;
    
    // 判定を行うかどうかのフラグ
    bool mEnabled       { true };
    
    // 自動で生成されたバウンディングボリューム
    std::unique_ptr<BoundingVolumeComponent> mBoundingVolume;
    
    // 自分のコライダー種別（ビットフラグ）
    uint32_t mFlags     { C_NONE };

    // 攻撃コライダーが与えるダメージ量（C_HITBOX以外では未使用）
    Knockback mKnockback;
    int mDamage         { 0 };
    
    // このフレーム中に衝突した相手の一覧
    std::vector<ColliderHandle> mContacts;
    
    // Trigger当たっても反応しない
    bool mIsTrigger     { false };
};

} // namespace toy
