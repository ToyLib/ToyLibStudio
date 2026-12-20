#pragma once

#include "KitScene/SceneLayoutDesc.h"
#include "KitStudio/GearPaths.h"

namespace toy::kit::detail {

inline std::string RuntimeSceneDirectory(const AssetManager& assets, const std::string& id)
{
    auto dir = SceneDirectory(id);
    if (!dir.empty() && GearPaths::IsManaged(assets))
    {
        return std::string(GearPaths::Root) + "/" + dir;
    }
    return dir;
}

} // namespace toy::kit::detail
