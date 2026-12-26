#pragma once
#include "KitProjectile/ProjectileAsset.h"
#include "KitCore/DefinitionPaths.h"
#include <vector>

namespace toy::kit {
ProjectileParticles LoadProjectileParticles(const DefinitionPaths& paths, const ProjectileDesc& desc);
// 作品ルートから、Action が ID で参照できる直下の定義ファイルを列挙する。
std::vector<std::string> ListProjectileIds(const DefinitionPaths& paths);

// JSON の配置にかかわらず、Lua は作品が指定したスクリプトディレクトリから解決する。
std::filesystem::path ProjectileScriptPath(const DefinitionPaths& paths, const std::string& name);
std::string ReadProjectileScript(const DefinitionPaths& paths, const std::string& name);
std::string ProjectileJson(const ProjectileDesc& desc);
// Read は JSON の構造と値、Load は参照する Lua まで検証する。
ProjectileDesc ParseProjectile(const std::string& json);
ProjectileDesc ReadProjectile(const std::filesystem::path& file);
ProjectileAsset LoadProjectile(const DefinitionPaths& paths, const std::filesystem::path& file);
void SaveProjectile(const DefinitionPaths& paths, const std::filesystem::path& file, const ProjectileDesc& desc, const ProjectileDesc* original = nullptr);

} // namespace toy::kit
