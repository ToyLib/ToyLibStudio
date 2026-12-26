#include "KitStudio/ProjectileDocument.h"
#include "FileChanges.h"
#include "Asset/AssetManager.h"
#include "Engine/Core/Application.h"
#include "KitCore/ProjectPaths.h"
#include "KitParticle/ParticleDefinition.h"
#include "KitStudio/AssetReferences.h"
#include <algorithm>

namespace toy::kit {
namespace fs = std::filesystem;
namespace {
ProjectileDocument::Scripts Sources(const ProjectileAsset& asset)
{
    ProjectileDocument::Scripts result;
    const auto& d = asset.desc;
    if (!d.individualScript.empty()) result[d.individualScript] = asset.individualSource;
    if (!d.groupScript.empty())
    {
        if (d.groupScript == d.individualScript && asset.individualSource != asset.groupSource)
            throw std::runtime_error("Use different filenames for different scripts.");
        result[d.groupScript] = asset.groupSource;
    }
    return result;
}

void CheckParticle(Application& app, const std::string& id)
{
    const auto particle = LoadParticle(app, id);
    if (particle.id.empty()) throw std::invalid_argument("Select an available particle.");
    ValidateReferences(DefinitionPaths(*app.GetAssetManager()), particle);
}
} // namespace

void ProjectileDocument::ValidateImpact(Application& app, const ProjectileDesc& desc)
{
    ValidateProjectile(desc);
    if (!desc.impact) return;
    const auto& hit = *desc.impact;
    if (!hit.particle.empty()) CheckParticle(app, hit.particle);
    if (!hit.hitSE.empty() && !fs::is_regular_file(DefinitionPaths::ResolveMounted(*app.GetAssetManager(), hit.hitSE)))
        throw std::invalid_argument("Missing impact sound " + hit.hitSE);
}

void ProjectileDocument::ValidateAssets(Application& app, const ProjectileDesc& desc)
{
    CheckParticle(app, desc.particle);
    ValidateImpact(app, desc);
}

fs::path ProjectileDocument::Destination(const DefinitionPaths& paths, const std::string& id)
{
    if (id.empty() || id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos)
        throw std::invalid_argument("Use letters, digits and _ for the name.");
    return paths.Resolve(DefinitionPaths::Projectile(id));
}

std::vector<std::string> ProjectileDocument::ListScripts(const DefinitionPaths& paths)
{
    std::vector<std::string> scripts;
    const auto folder = paths.DefinitionDirectory(DefinitionPaths::ProjectileScripts);
    if (!fs::is_directory(folder)) return scripts;
    for (const auto& entry : fs::directory_iterator(folder))
        if (!entry.is_symlink() && entry.is_regular_file() && entry.path().extension() == ".lua" &&
            DefinitionPaths::ValidId(entry.path().stem().string()))
            scripts.push_back(entry.path().filename().string());
    std::sort(scripts.begin(), scripts.end());
    return scripts;
}

ProjectileAsset ProjectileDocument::Open(const DefinitionPaths& paths, const fs::path& file)
{
    auto next = file.empty() ? ProjectileAsset{} : LoadProjectile(paths, file);
    originals = Sources(next);
    opened = file;
    baseline = next;
    return next;
}

std::string ProjectileDocument::SelectScript(const DefinitionPaths& paths, const std::string& name)
{
    auto source = ReadProjectileScript(paths, name);
    originals[name] = source;
    return source;
}

ProjectileDocument::Update ProjectileDocument::AcceptScript(ProjectileAsset& asset, const std::string& name,
                                                              const std::string& source)
{
    auto it = originals.find(name);
    if (it == originals.end() || it->second == source) return Update::Unchanged;
    const auto& d = asset.desc;
    if ((d.individualScript == name && asset.individualSource != it->second) ||
        (d.groupScript == name && asset.groupSource != it->second))
        return Update::Conflict;
    for (auto* value : {&asset, &baseline})
    {
        if (value->desc.individualScript == name) value->individualSource = source;
        if (value->desc.groupScript == name) value->groupSource = source;
    }
    it->second = source;
    return Update::Accepted;
}

ProjectileDocument::Scripts ProjectileDocument::Save(const DefinitionPaths& paths, const fs::path& file, ProjectileAsset& asset, bool shareLua)
{
    auto output = asset;
    auto& desc = output.desc;
    if (!opened.empty() && file != opened && !shareLua)
    {
        auto clone = [&](std::string& name, const char* suffix) {
            if (!originals.contains(name)) return;
            auto target = file.stem().string() + suffix + ".lua";
            if (originals.contains(target) || fs::exists(ProjectileScriptPath(paths, target)))
                throw std::runtime_error("Lua already exists: " + target);
            name = target;
        };
        clone(desc.individualScript, "Individual");
        if (asset.desc.groupScript == asset.desc.individualScript) desc.groupScript = desc.individualScript;
        else clone(desc.groupScript, "Group");
    }
    ValidateProjectileAsset(output);
    auto sources = Sources(output);
    Scripts written;
    std::vector<detail::FileChange> changes;
    changes.reserve(sources.size());
    try
    {
        for (const auto& [name, source] : sources)
        {
            detail::FileChange change{ProjectileScriptPath(paths, name), std::nullopt, source};
            if (auto it = originals.find(name); it != originals.end())
            {
                if (ReadProjectileScript(paths, name) != it->second)
                    throw std::runtime_error("Script changed on disk. Reload " + name);
                if (source == it->second) continue;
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
        detail::RollbackFiles(changes);
        throw;
    }
    asset = std::move(output);
    originals = std::move(sources);
    opened = file;
    baseline = asset;
    return written;
}
} // namespace toy::kit
