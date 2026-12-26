#pragma once
#include "KitCore/DefinitionPaths.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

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

    float LifeTime() const { return motion.chargeSec + flightSec; }
};

// 実行用に読み込んだソースと Designer の編集中のソース。JSON にはファイル名だけを記録する。
struct ProjectileAsset
{
    bool operator==(const ProjectileAsset&) const = default;
    ProjectileDesc desc;
    std::string individualSource;
    std::string groupSource;
};

// 作品ルートから、Action が ID で参照できる直下の定義ファイルを列挙する。
std::vector<std::string> ListProjectileIds(const DefinitionPaths& paths);

// JSON の配置にかかわらず、Lua は作品が指定したスクリプトディレクトリから解決する。
std::filesystem::path ProjectileScriptPath(const DefinitionPaths& paths, const std::string& name);
std::string ReadProjectileScript(const DefinitionPaths& paths, const std::string& name);
void ValidateProjectileAsset(const ProjectileAsset& asset);
void ValidateProjectile(const ProjectileDesc& desc);
std::string ProjectileJson(const ProjectileDesc& desc);
// Read は JSON の構造と値、Load は参照する Lua まで検証する。
ProjectileDesc ReadProjectile(const std::filesystem::path& file);
ProjectileAsset LoadProjectile(const DefinitionPaths& paths, const std::filesystem::path& file);
void SaveProjectile(const DefinitionPaths& paths, const std::filesystem::path& file, const ProjectileDesc& desc, const ProjectileDesc* original = nullptr);

} // namespace toy::kit
