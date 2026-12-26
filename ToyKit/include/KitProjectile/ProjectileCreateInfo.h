#pragma once

#include "KitProjectile/ProjectileDesc.h"
#include "Physics/Knockback.h"
#include "Utils/IntParameters.h"
#include "KitObject/EffectActorDesc.h"
#include "Utils/MathUtil.h"

#include <cstdint>
#include <optional>
#include <string>

namespace toy::kit {

//=============================================================================
// ProjectileCreateInfo
//  飛翔物や一時エフェクトの見た目、寿命、当たり判定を指定する。
//  移動経路は生成後にゲーム側で制御する。
//=============================================================================
struct ProjectileCreateInfo
{
    EffectActorDesc effect;

    // 寿命（秒）。経過したら IsExpired() が true になる。
    // 実際に破棄するかどうか（Scene側で回収するか等）は Game Logic が判断する。
    float lifeTime { 1.0f };

    // 当たり判定（任意）。colliderHalfSize が 0 なら当たり判定を持たない。
    // colliderFlags には発射側のチームと C_HITBOX を指定する。
    // 見た目だけの演出では既定値のままにし、衝突を検出する場合は判定箱の半辺の長さを指定する。
    float    colliderHalfSize { 0.0f };
    uint32_t colliderFlags    { 0 };
    toy::Knockback knockback;
    IntParameters hitParameters;
    std::optional<ParticleEffectDesc> impactParticle;
};

// 解決済みの粒子の適用と寿命の計算をゲームとプレビューで共有する。攻撃判定は発射側で補う。
ProjectileCreateInfo MakeProjectileCreateInfo(const ProjectileDesc& desc, const ParticleEffectDesc& particle);

} // namespace toy::kit
