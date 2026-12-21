#pragma once

#include <algorithm>
#include <optional>
#include "KitBehavior/Presets/FleeBehaviorDesc.h"
#include "KitCharacter/MotionDesc.h"
#include "KitGameplay/TargetSelector.h"

namespace toy::kit::character {

// None は通常行動のみ。OnSight は視界センサーでの発見、OnDamage は HP 減少がきっかけ。
// OnSight には本体の enableVision と検知マスク、OnDamage には作品側の被弾処理と状態参照 が必要。
// 攻撃を命中させるには、本体側にも攻撃判定（CharacterCreateInfo::enableAttackCollider）を用意する。
enum class CombatTrigger { None, OnSight, OnDamage };

enum class CombatStyle { Aggressive, Balanced, Defensive, Custom };
inline constexpr const char* CombatStyleNames[] = {"Aggressive", "Balanced", "Defensive", "Custom"};

// 戦闘中の間合い・テンポ・行動選択。距離はXZ平面、時間は秒、確率は0～1。
struct CombatPersonality
{
    // 攻撃を始める中心間距離の上限。攻撃コライダーの奥行きは CharacterCreateInfo で調整する。
    // 本体同士が押し合って到達できる距離より小さくすると、近づいても攻撃に移れない。
    float attackRange { 4.0f };
    float moveSpeed   { 8.0f };
    // Chase に入るたびに計測し直す。接近中も時間が進むため、追跡に1秒以上かかった場合は
    // 既定値なら間合いに入ったフレームで攻撃を予約できる。
    float attackCooldownSec { 1.0f };

    // 離脱は相手に背を向けて走り、その後に振り返る。移動距離の目安は速度 × 秒数。
    // 既定値では約9m離れ、1秒間相手の様子を見る。
    float retreatSpeed { 6.0f };
    float retreatSec   { 1.5f };
    float observeSec   { 1.0f };

    // 横移動は入場時に左右を決め、相手を中心に円弧を描く。速度は円周に沿った移動速度。
    float strafeSec   { 0.8f };
    float strafeSpeed { 3.0f };

    // 攻撃後、相手が間合いの2倍以内にいるときの離脱確率。残りの確率で横移動する。
    // 残り HP が最大 HP × lowHpRatio 以下なら lowHpRetreatChance に切り替える。
    float retreatChance      { 0.55f };
    float lowHpRetreatChance { 0.90f };
    float lowHpRatio         { 0.40f };

    // 離脱して観察を終えた後の抽選。横移動を挟む確率で、残りは直接追跡に戻る。
    float strafeAfterObserveChance { 0.60f };

    bool approachOnAttack { false };
    float maxApproach     { 2.5f };

    float ApproachDistance() const { return approachOnAttack ? maxApproach : 0.0f; }
    float AttackStartRange(float reach) const
    {
        return std::min(attackRange, reach + ApproachDistance());
    }

    bool operator==(const CombatPersonality&) const = default;
};

// 間合い・移動速度・横移動時間はキャラクター固有。Custom は現在値を維持する。
inline CombatPersonality MakeCombatPersonality(CombatStyle style, CombatPersonality base = {})
{
    if (style == CombatStyle::Custom)
    {
        return base;
    }

    CombatPersonality result;
    result.attackRange = base.attackRange;
    result.approachOnAttack = base.approachOnAttack;
    result.maxApproach = base.maxApproach;
    result.moveSpeed = base.moveSpeed;
    result.retreatSpeed = base.retreatSpeed;
    result.strafeSpeed = base.strafeSpeed;
    result.strafeSec = base.strafeSec;
    if (style == CombatStyle::Aggressive)
    {
        result.attackCooldownSec = 0.5f;
        result.retreatChance = 0.15f;
        result.lowHpRatio = 0.20f;
        result.lowHpRetreatChance = 0.45f;
        result.retreatSec = 0.6f;
        result.observeSec = 0.3f;
        result.strafeAfterObserveChance = 0.25f;
    }
    else if (style == CombatStyle::Defensive)
    {
        result.attackCooldownSec = 1.8f;
        result.retreatChance = 0.85f;
        result.lowHpRatio = 0.60f;
        result.lowHpRetreatChance = 1.0f;
        result.retreatSec = 2.0f;
        result.observeSec = 1.8f;
        result.strafeAfterObserveChance = 0.80f;
    }
    return result;
}

// 新しい対象の選択方針と、被弾で反撃先を切り替えた後の待ち時間（秒）。
// 同じ対象を維持できる間は、より近い候補が現れても policy による選び直しは行わない。
struct TargetingDesc
{
    TargetPolicy policy     { TargetPolicy::Nearest };
    float switchCooldownSec { 1.5f };
};

//=============================================================================
// CombatBehaviorDesc
//  平常時の行動、戦闘の開始・終了条件、戦闘中の動き方をまとめた実行時設定。
//=============================================================================
struct CombatBehaviorDesc
{
    CombatTrigger trigger { CombatTrigger::None };
    // 戦闘中は背を向けて離脱することもあるため、視界から外れてもこの距離までは追跡を継続する。
    // この値以上で戦闘終了。発見できる距離は本体の visionMaxDist でも制限される。
    float disengageDistance { 30.0f };
    CombatPersonality personality;

    // 戦闘と通常行動で待機を共有する。攻撃終了後もこの待機へ戻る。
    MotionDesc motions;
    float animBlendSec { 0.5f };

    // 平常時は逃走設定を優先し、未指定なら半径に応じて徘徊または待機する。
    float wanderRadius { 0.0f };
    std::optional<FleeBehaviorDesc> roaming;
};

} // namespace toy::kit::character
