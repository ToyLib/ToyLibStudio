#pragma once

#include "Utils/MathUtil.h"
#include "Utils/IntParameters.h"
#include "KitWorld/Prefab/TargetHandle.h"

namespace toy {
class Actor;
class ColliderComponent;
} // namespace toy

namespace toy::kit {

//=============================================================================
// CollisionEvent
//  Prefab の接触を通知する。接触相手の種類は受け取り側が other->GetFlags() で判定する。
//=============================================================================
struct CollisionEvent
{
    // 接触相手が所有する。フレームをまたいで Prefab を追う場合は通知中に TargetHandle を取得する。
    toy::ColliderComponent* other{};
    const toy::ColliderComponent* self{};
};

//=============================================================================
// GroundedEvent
//  接地状態が変化した「事実」を通知する（IsGrounded の立ち上がり/立ち下がり）。
//=============================================================================
struct GroundedEvent
{
    bool grounded{};
};

// 攻撃モーションが判定開始位置（AttackTiming::hitStart）に達した事実を一度だけ通知する。
// 飛び道具や魔法の発動タイミングに使う。
struct AttackActiveEvent
{
    int clipIndex{-1};
};

// HPが減った後に通知する。amount は実際に減ったHP。
struct DamageEvent
{
    int amount;
    int remainingHp;
    Vector3 hitDirection{}; // 攻撃者から被弾者への水平単位ベクトル。方向不明ならゼロ
    TargetHandle attacker{}; // HP を減らした本人。直接の ReceiveHit では空。
    bool guarded{};
};

// 部位倍率の適用後、作品の防御力を適用する前の攻撃値。
struct GuardedEvent
{
    int incoming{}, reduced{};
    Vector3 hitDirection{};
};

// 接触開始または直接の ReceiveHit で、HPの有無にかかわらず被弾側に通知する。
struct AttackReceivedEvent
{
    toy::Actor* attacker; // 通知中のみ参照
    Vector3 position;
    IntParameters parameters;
};

// 相手のHPを減らした攻撃側に通知する。
struct AttackHitEvent
{
    toy::Actor* target; // 通知中のみ参照
    Vector3 position;   // 両コライダーのワールドAABBの重なりの中心（近似）
    int damage;
    int remainingHp;
};

//=============================================================================
// PlayModeEvent
//  初回の状態確定時とロック状態の変更時に通知する。locked は対象をロックしているかを表す。
//  状態に応じたカメラの切り替えは通知を受けたゲーム側で行う。
//=============================================================================
struct PlayModeEvent
{
    bool locked{};
};

} // namespace toy::kit
