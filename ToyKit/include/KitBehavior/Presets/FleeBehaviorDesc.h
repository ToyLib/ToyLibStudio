#pragma once

namespace toy::kit {

//=============================================================================
// FleeBehaviorDesc
//  逃走と観察の移動条件、再生クリップ、継続時間を指定する。
//=============================================================================
struct FleeBehaviorDesc
{
    // 逃走開始は本体の視界で判定する。逃走中は対象に背を向けるため、見失いは水平距離で判定する。
    float loseDistance { 22.0f }; // 見失い判定の基準距離（XZ距離）
    float moveSpeed    { 4.0f };  // 逃走速度

    int idleAnim { 0 }; // Idle（見失って落ち着いている）に再生するアニメーションクリップ
    int fleeAnim { 0 }; // 逃走中に再生するアニメーションクリップ

    float animBlendSec { 0.3f }; // Idle/Flee切換え時のアニメーションブレンド時間
    float stopRange    { 0.0f }; // このXZ距離以内では逃げずに待機する。0以下で無効。
    // 逃走と振り返りの時間（秒）。fleeDurationMax が0以下なら距離だけで逃走を終了。
    float fleeDurationMin    { 1.0f };
    float fleeDurationMax    { 0.0f };

    // 観察時間は再逃走までの最短の待ち時間。時間が過ぎても相手が遠ければ観察を続ける。
    float observeDurationMin { 0.5f };
    float observeDurationMax { 2.0f };
    float resumeFleeDistance { 10.0f }; // 観察後、この距離以内で再逃走（stopRange を優先）
};

} // namespace toy::kit
