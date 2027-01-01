#pragma once

#include "KitWorld/Prefab/Prefab.h"

namespace toy::kit {

//=============================================================================
// AttackTiming
//  攻撃クリップの進捗（0～1）で判定期間を指定する。hitStart を含み、hitEnd は含まない。
//  近接判定を使わない場合も、hitStart に達すると OnAttackActive が通知される。
//=============================================================================
struct AttackTiming
{
    float hitStart;
    float hitEnd;
    float attackRange{3.0f};
    float maxApproach{}; // 0ならその場で攻撃
    float returnRatio{1.0f}; // 実際に踏み込んだ距離のうち戻る割合
    bool  useHitbox{true};   // false: 近接判定を出さない（飛び道具・魔法）
};

class Character;

namespace detail {

// Character が値として所有する。対象の Collider は攻撃開始時だけ参照する。
class CharacterCombat
{
public:
    // duration は秒単位。停止中に再度呼ぶと、残り時間と今回の指定の長い方を採用する。
    void StartHitStop(float duration);
    bool IsHitStopping() const { return mHitStopRemaining > 0.0f; }
    float ConsumeHitStop(float dt);

    void StartKnockback(Vector3 direction, float distance, float duration);
    bool IsKnockedBack() const { return mKnockbackRemaining > 0.0f; }
    Vector3 AdvanceKnockback(float dt);
    void StopKnockback() { mKnockbackRemaining = 0.0f; }

    Vector3 ApproachOffset() const { return mApproachOffset; }
    std::uint64_t AttackId() const { return IsAttacking() ? mAttackId : 0; }
    bool IsAttacking() const { return mAttackClip >= 0; }
    void BeginAttack(Character& body, int clip, AttackTiming timing, const toy::ColliderComponent* target);
    void CancelAttack(Character& body);
    void UpdateAttack(Character& body);

private:
    void UpdateAttackMovement(Character& body, float progress);

    float mHitStopRemaining{};
    Vector3 mKnockbackOffset{};
    float mKnockbackDuration{};
    float mKnockbackRemaining{};

    std::uint64_t mAttackId{};
    int mAttackClip{-1};
    AttackTiming mAttackTiming{};
    Vector3 mAttackOrigin{};
    Vector3 mApproachOffset{};
    float mLastAttackProgress{};
    bool  mAttackActiveEmitted{};
};

} // namespace detail
} // namespace toy::kit
