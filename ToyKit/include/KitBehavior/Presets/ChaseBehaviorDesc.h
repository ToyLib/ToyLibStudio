#pragma once

namespace toy::kit {

//=============================================================================
// ChaseBehaviorDesc
//  追跡の開始には本体の視界センサーを使い、終了は対象との水平距離で判定する。
//=============================================================================
struct ChaseBehaviorDesc
{
    // 追跡中に loseDistance × loseRangeMultiplier を超えると対象を見失う。
    float loseDistance        { 30.0f }; // 見失い判定の基準距離（XZ距離）
    float moveSpeed           { 8.0f };  // 追跡速度
    float stopRange           { 4.0f };  // この距離以内で待機に戻り、離れるまで追跡を再開しない

    // 既定値では 30 × 1.5 で、水平距離が 45 を超えると追跡を終了する。
    float loseRangeMultiplier { 1.5f };  // 見失い距離の倍率

    int idleAnim  { 0 }; // Idle（索敵中/接近しすぎて待機中）に再生するアニメーションクリップ
    int chaseAnim { 0 }; // 追跡中に再生するアニメーションクリップ

    float animBlendSec { 0.5f }; // Idle/Chase切換え時のアニメーションブレンド時間
};

} // namespace toy::kit
