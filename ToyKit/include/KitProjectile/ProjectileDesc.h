#pragma once
#include <optional>
#include <string>

namespace toy::kit {

struct ProjectileMotionDesc
{
    bool operator==(const ProjectileMotionDesc&) const = default;
    float speed = 0.f;
    float chargeSec = 0.f;
    float homingRate = 0.f; // 0 で直進。正なら発射前は対象を向き、発射後は徐々に旋回する。
};

inline constexpr int MaxProjectileCount = 4096;

// 周回配置と離脱。角度は度、時間は秒。intervalSec が 0 のとき一斉に離脱する。
struct OrbitDesc
{
    bool operator==(const OrbitDesc&) const = default;
    void Validate(float speed) const;
    int count = 8;
    float radius = 2;
    float orbitSec = 1;
    float intervalSec = 0;
    float startDeg = 0;
    float arcDeg = 360;
    bool radial = false;
    float startHeight = 0; // 発動者を基準にした周回開始時の高さ
};

// 攻撃用の弾だけが参照する。回復演出や軌道のプレビューには攻撃判定を作らない。
struct ProjectileImpactDesc
{
    bool operator==(const ProjectileImpactDesc&) const = default;
    float colliderHalfSize = .5f;
    int damage = 0;
    bool inheritKnockback = true;
    float lingerSec = 0;
    std::string particle;
    float particleSec = .35f;
    std::string hitSE;
    float volume = 1;
};

// Projectiles/*.json と Designer の編集値。orbit がある場合は弾幕として生成する。
struct ProjectileDesc
{
    bool operator==(const ProjectileDesc&) const = default;
    std::string particle;
    ProjectileMotionDesc motion{25, .3f, 3};
    float flightSec = 1.5f; // 溜めを除き、周回と停止を含む。
    std::optional<OrbitDesc> orbit;
    std::string individualScript;
    std::string groupScript;
    std::optional<ProjectileImpactDesc> impact;

    void Validate() const;
    static void ValidateScriptName(const std::string& name);
    float LifeTime() const { return motion.chargeSec + flightSec; }
};

}
