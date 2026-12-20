#pragma once

#include "KitScene/SceneLayoutDesc.h"
#include "KitStudio/StudioPaths.h"

namespace toy::kit::detail {

inline std::string RuntimeSceneDirectory(const AssetManager& assets, const std::string& id)
{
    auto dir = SceneDirectory(id);
    if (!dir.empty() && StudioPaths::IsManaged(assets))
    {
        return std::string(StudioPaths::Root) + "/" + dir;
    }
    return dir;
}

} // namespace toy::kit::detail
