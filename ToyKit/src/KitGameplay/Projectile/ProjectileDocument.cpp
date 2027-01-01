#include "KitScript/LuaSourceCache.h"
#include "KitCharacter/Asset/CharacterResolver.h"
#include "KitGameplay/Projectile/ProjectileJson.h"
#include "KitGameplay/Projectile/ProjectileResolver.h"
#include "KitWorld/Particle/ParticleJson.h"
#include "KitGameplay/Projectile/ProjectileDocument.h"
#include "../../KitStudio/Document/FileChanges.h"
#include "KitCore/Project/ProjectPaths.h"
#include "KitWorld/Particle/ParticleEffectDesc.h"
#include "KitStudio/Asset/AssetReferences.h"
#include <algorithm>

namespace toy::kit {
namespace fs = std::filesystem;
namespace {
ProjectileDocument::Scripts Sources(const ProjectileAsset& asset)
{
    ProjectileDocument::Scripts result;
    const auto& d = asset.desc;
    if (!d.individualScript.empty())
    {
        result[d.individualScript] = asset.individualSource;
    }
    if (!d.groupScript.empty())
    {
        if (d.groupScript == d.individualScript && asset.individualSource != asset.groupSource)
        {
            throw std::runtime_error("Use different filenames for different scripts.");
        }
        result[d.groupScript] = asset.groupSource;
    }
    return result;
}

} // namespace

ProjectileParticles ProjectileDocument::ResolvePreview(const DefinitionPaths& paths, const ProjectileDesc& desc)
{
    desc.Validate();
    const DefinitionFiles files(paths, DefinitionPaths::Particles);
    ParticleCatalog particles;
    auto add = [&](const std::string& id) {
        if (particles.contains(id))
        {
            return;
        }
        if (!files.Entries().contains(id))
        {
            throw std::invalid_argument("Select an available particle.");
        }
        auto particle = ReadParticle(paths.JsonSource(DefinitionPaths::Particles, files.Require(id)));
        ValidateReferences(paths, particle);
        particles.emplace(id, std::move(particle));
    };
    add(desc.particle);
    if (desc.impact)
    {
        const auto& hit = *desc.impact;
        if (!hit.particle.empty())
        {
            add(hit.particle);
        }
        if (!hit.hitSE.empty() && !fs::is_regular_file(paths.Resolve(hit.hitSE)))
        {
            throw std::invalid_argument("Missing impact sound " + hit.hitSE);
        }
    }
    return ResolveProjectileParticles(particles, desc);
}

fs::path ProjectileDocument::Destination(const DefinitionPaths& paths, const std::string& id)
{
    if (!DefinitionPaths::ValidId(id))
    {
        throw std::invalid_argument("Use letters, digits and _ for the name.");
    }
    return paths.RequireDefinitionFile(DefinitionPaths::Projectile(id));
}

std::vector<std::string> ProjectileDocument::ListScripts(const DefinitionPaths& paths)
{
    std::vector<std::string> scripts;
    const auto folder = paths.Directory(DefinitionPaths::ProjectileScripts);
    if (!fs::is_directory(folder))
    {
        return scripts;
    }
    for (const auto& entry : fs::directory_iterator(folder))
    {
        if (!entry.is_symlink() && entry.is_regular_file() && entry.path().extension() == ".lua" &&
            DefinitionPaths::ValidId(entry.path().stem().string()))
        {
            scripts.push_back(entry.path().filename().string());
        }
    }
    std::sort(scripts.begin(), scripts.end());
    return scripts;
}

ProjectileAsset ProjectileDocument::Open(const DefinitionPaths& paths, const fs::path& file)
{
    auto next = file.empty() ? ProjectileAsset{} : runtime::ResolveProjectile(paths, file);
    originals = Sources(next);
    opened = file;
    baseline = next;
    return next;
}

std::string ProjectileDocument::SelectScript(const DefinitionPaths& paths, const std::string& name)
{
    auto source = runtime::ReadLuaSource(paths.ProjectileScript(name));
    originals[name] = source;
    return source;
}

ProjectileDocument::Update ProjectileDocument::AcceptScript(ProjectileAsset& asset, const std::string& name,
                                                              const std::string& source)
{
    auto it = originals.find(name);
    if (it == originals.end() || it->second == source)
    {
        return Update::Unchanged;
    }
    const auto& d = asset.desc;
    if ((d.individualScript == name && asset.individualSource != it->second) ||
        (d.groupScript == name && asset.groupSource != it->second))
    {
        return Update::Conflict;
    }
    for (auto* value : {&asset, &baseline})
    {
        if (value->desc.individualScript == name)
        {
            value->individualSource = source;
        }
        if (value->desc.groupScript == name)
        {
            value->groupSource = source;
        }
    }
    it->second = source;
    return Update::Accepted;
}

ProjectileDocument::Scripts ProjectileDocument::Save(const DefinitionPaths& paths, const fs::path& file, ProjectileAsset& asset, bool shareLua)
{
    if (file != Destination(paths, file.stem().string()))
    {
        throw std::runtime_error("Invalid projectile destination");
    }
    auto output = asset;
    auto& desc = output.desc;
    if (!opened.empty() && file != opened && !shareLua)
    {
        auto clone = [&](std::string& name, const char* suffix) {
            if (!originals.contains(name))
            {
                return;
            }
            auto target = DefinitionPaths::LuaFile(file.stem().string() + suffix);
            if (originals.contains(target) || fs::exists(paths.ProjectileScript(target)))
            {
                throw std::runtime_error("Lua already exists: " + target);
            }
            name = target;
        };
        clone(desc.individualScript, "Individual");
        if (asset.desc.groupScript == asset.desc.individualScript)
        {
            desc.groupScript = desc.individualScript;
        }
        else
        {
            clone(desc.groupScript, "Group");
        }
    }
    output.Validate();
    auto sources = Sources(output);
    Scripts written;
    std::vector<detail::FileChange> changes;
    changes.reserve(sources.size());
    try
    {
        for (const auto& [name, source] : sources)
        {
            detail::FileChange change{paths.ProjectileScript(name), std::nullopt, source};
            if (auto it = originals.find(name); it != originals.end())
            {
                if (runtime::ReadLuaSource(paths.ProjectileScript(name)) != it->second)
                {
                    throw std::runtime_error("Script changed on disk. Reload " + name);
                }
                if (source == it->second)
                {
                    continue;
                }
                change.before = it->second;
            }
            WriteText(change.file, source, change.before.has_value());
            changes.push_back(std::move(change));
            written.emplace(name, source);
        }
        SaveProjectile(paths, file, desc, file == opened ? &baseline.desc : nullptr);
    }
    catch (...)
    {
        detail::RollbackFiles(paths, changes);
        throw;
    }
    asset = std::move(output);
    originals = std::move(sources);
    opened = file;
    baseline = asset;
    return written;
}
} // namespace toy::kit
