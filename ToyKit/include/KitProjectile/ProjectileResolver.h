#pragma once
#include "KitCore/DefinitionPaths.h"
#include "KitCore/LuaSourceCache.h"
#include "KitProjectile/ProjectileAsset.h"

namespace toy::kit::runtime {
// シーンは共通キャッシュを渡す。編集用の単発読み込みは毎回最新の Lua を取得する。
ProjectileAsset ResolveProjectile(const DefinitionPaths& paths, const std::filesystem::path& file,
                                  LuaSourceCache& sources);
ProjectileAsset ResolveProjectile(const DefinitionPaths& paths, const std::filesystem::path& file);
}
