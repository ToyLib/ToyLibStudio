#pragma once
#include "KitGameplay/Projectile/ProjectileDesc.h"
#include "KitCore/Project/DefinitionPaths.h"
#include <vector>

namespace toy::kit {
// 作品ルートから、Action が ID で参照できる直下の定義ファイルを列挙する。
std::vector<std::string> ListProjectileIds(const DefinitionPaths& paths);

std::string ProjectileJson(const ProjectileDesc& desc);
ProjectileDesc ParseProjectile(const std::string& json);
ProjectileDesc ReadProjectile(const std::filesystem::path& file);
void SaveProjectile(const DefinitionPaths& paths, const std::filesystem::path& file, const ProjectileDesc& desc, const ProjectileDesc* original = nullptr);

} // namespace toy::kit
