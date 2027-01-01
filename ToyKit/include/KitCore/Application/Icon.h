#pragma once
#include "KitCore/Project/DefinitionPaths.h"
#include <stdexcept>
namespace toy::kit {
inline void ValidateIcon(const std::string& icon)
{
    if (!icon.empty())
    {
        const std::filesystem::path path(icon);
        if (!icon.starts_with(DefinitionPaths::Prefix(DefinitionPaths::Textures)) ||
            path.lexically_normal().generic_string() != icon || icon.find_first_of("\\:") != icon.npos ||
            !path.has_filename() || path.filename() == ".." || icon.find('\0') != icon.npos)
        {
            throw std::invalid_argument("Invalid icon: " + icon);
        }
    }
}

inline void RequireIcon(const DefinitionPaths& paths, const std::string& icon)
{
    ValidateIcon(icon);
    if (!icon.empty() && !std::filesystem::is_regular_file(paths.RequireDefinitionFile(icon)))
    {
        throw std::invalid_argument("Missing icon: " + icon);
    }
}
}
