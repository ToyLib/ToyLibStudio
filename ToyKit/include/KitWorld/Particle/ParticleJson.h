#pragma once
#include "KitCore/Project/DefinitionPaths.h"
#include "KitWorld/Particle/ParticleCatalog.h"
#include <filesystem>
#include <vector>
#include <map>
#include <functional>

namespace toy::kit {
class DefinitionPaths;
ParticleEffectDesc ParseParticle(const std::string& json);
std::string ParticleJson(const ParticleEffectDesc& value);
ParticleEffectDesc ReadParticle(const std::filesystem::path& file);
void SaveParticle(const DefinitionPaths& paths, const std::filesystem::path& file, const ParticleEffectDesc& value, const ParticleEffectDesc* original = nullptr);
ParticleEffectDesc LoadParticle(const DefinitionPaths& paths, const std::string& id);
ParticleCatalog ReadParticleCatalog(const DefinitionPaths& paths,
    const std::function<void(const std::string&, const std::string&, const std::string&)>& onError = {});
std::vector<std::string> ListParticleIds(const DefinitionPaths& paths);
}
