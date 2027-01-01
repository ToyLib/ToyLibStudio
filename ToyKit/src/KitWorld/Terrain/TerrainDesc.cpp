#include "KitWorld/Terrain/TerrainDesc.h"
#include <filesystem>

namespace toy::kit {

void TerrainDesc::Validate() const
{
    grid.Validate();
    const std::filesystem::path path(texture);
    if (texture.empty() || path.has_root_path() || texture.find_first_of("\\:") != std::string::npos ||
        texture.find('\0') != std::string::npos || std::find(path.begin(),path.end(),"..") != path.end() ||
        !std::all_of(color.begin(),color.end(),[](float v){ return v >= 0 && v <= 1; }) ||
        !std::all_of(repeat.begin(),repeat.end(),[](float v){ return v > 0 && v <= 1024; }) ||
        !(shininess >= 1 && shininess <= 256))
    {
        throw std::runtime_error("Invalid terrain material");
    }
}

} // namespace toy::kit
