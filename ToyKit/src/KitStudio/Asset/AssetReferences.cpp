#include "KitWorld/Particle/ParticleJson.h"
#include "KitStudio/Asset/AssetReferences.h"
#include "KitWorld/Object/ObjectDesc.h"
#include <stdexcept>

namespace toy::kit {
namespace fs = std::filesystem;

DefinitionFiles::DefinitionFiles(const DefinitionPaths& paths, const char* directory) : folder(directory)
{
    for (const auto& file : paths.Files(directory, {".json"}))
    {
        auto [entry, unique] = files.emplace(fs::path(file).stem().string(), file);
        if (!unique)
        {
            entry->second.clear();
        }
    }
}

const std::string& DefinitionFiles::Require(const std::string& id) const
{
    const auto it = files.find(id);
    if (it == files.end())
    {
        throw std::runtime_error("Missing " + folder + " ID: " + id);
    }
    if (it->second.empty())
    {
        throw std::runtime_error("Duplicate " + folder + " ID: " + id);
    }
    return it->second;
}

fs::path DefinitionFiles::Destination(const DefinitionPaths& paths, const std::string& id, const fs::path& opened) const
{
    if (!DefinitionPaths::ValidId(id))
    {
        throw std::invalid_argument("Invalid " + folder + " ID: " + id);
    }
    if (files.contains(id) && paths.Resolve(Require(id)) != opened)
    {
        throw std::runtime_error("ID already exists: " + id);
    }
    const auto file = opened.empty() ? paths.Resolve(DefinitionPaths::Folder(folder.c_str()) / DefinitionPaths::JsonFile(id)) : opened;
    if (!file.empty())
    {
        paths.RequireJsonFile(folder.c_str(), file, id);
    }
    return file;
}

namespace {
void RequireAsset(const DefinitionPaths& paths, const std::string& path)
{
    if (!path.empty() && !fs::is_regular_file(paths.Resolve(path)))
    {
        throw std::runtime_error("Missing asset: " + path);
    }
}
}

void ValidateReferences(const DefinitionPaths& paths, const ParticleEffectDesc& particle)
{
    RequireAsset(paths, particle.texture);
}

void ValidateReferences(const DefinitionPaths& paths, const ObjectDesc& object)
{
    RequireAsset(paths, object.model);
    RequireAsset(paths, object.texture);
    RequireAsset(paths, object.sound);
    if (object.particles.empty())
    {
        return;
    }
    const DefinitionFiles particles(paths, DefinitionPaths::Particles);
    for (const auto& ref : object.particles)
    {
        ValidateReferences(paths, ReadParticle(paths.JsonSource(DefinitionPaths::Particles, particles.Require(ref.type))));
    }
}
} // namespace toy::kit
