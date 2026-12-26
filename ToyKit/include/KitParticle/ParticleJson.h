#pragma once
#include "KitParticle/ParticleEffectDesc.h"
#include <filesystem>
#include <vector>

namespace toy::kit {
class DefinitionPaths;
ParticleEffectDesc ParseParticle(const std::string& json);
std::string ParticleJson(const ParticleEffectDesc& value);
ParticleEffectDesc ReadParticle(const std::filesystem::path& file);
void SaveParticle(const std::filesystem::path& file, const ParticleEffectDesc& value, const ParticleEffectDesc* original = nullptr);
ParticleEffectDesc LoadParticle(const DefinitionPaths& paths, const std::string& id);
std::vector<std::string> ListParticleIds(const DefinitionPaths& paths);
}
