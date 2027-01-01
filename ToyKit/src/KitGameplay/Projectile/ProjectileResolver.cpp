#include "KitGameplay/Projectile/ProjectileResolver.h"
#include "KitGameplay/Projectile/ProjectileJson.h"

namespace toy::kit::runtime {
ProjectileAsset ResolveProjectile(const DefinitionPaths& paths, const std::filesystem::path& file, LuaSourceCache& sources)
{
    paths.RequireJsonFile(DefinitionPaths::Projectiles, file, file.stem().string());
    ProjectileAsset asset;
    asset.desc = ReadProjectile(file);
    const auto& desc = asset.desc;
    if (!desc.individualScript.empty())
    {
        asset.individualSource = *sources.Read(paths.ProjectileScript(desc.individualScript));
    }
    if (!desc.groupScript.empty())
    {
        asset.groupSource = *sources.Read(paths.ProjectileScript(desc.groupScript));
    }
    asset.Validate();
    return asset;
}

ProjectileAsset ResolveProjectile(const DefinitionPaths& paths, const std::filesystem::path& file)
{
    LuaSourceCache sources;
    return ResolveProjectile(paths, file, sources);
}
}
