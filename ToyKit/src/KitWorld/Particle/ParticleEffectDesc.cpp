#include "KitWorld/Particle/ParticleEffectDesc.h"
#include "KitCore/Project/DefinitionPaths.h"
#include <stdexcept>

namespace toy::kit {
void ParticleEffectDesc::Validate() const
{
    if (!DefinitionPaths::ValidId(id))
    {
        throw std::invalid_argument("Invalid particle ID");
    }
    const std::filesystem::path path(texture);
    if (!(texture.starts_with(DefinitionPaths::Prefix(DefinitionPaths::Textures)) && path.has_filename() &&
          path.lexically_normal() == path && texture.find_first_of("\\:") == std::string::npos &&
          texture.find('\0') == std::string::npos))
    {
        throw std::invalid_argument("Invalid particle texture");
    }
    if (!desc.IsValid())
    {
        throw std::invalid_argument("Invalid particle settings");
    }
    if (light && !light->IsValid())
    {
        throw std::invalid_argument("Invalid particle light");
    }
}
}
