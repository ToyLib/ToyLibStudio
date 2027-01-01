#include "KitStudio/Settings/DirectorySettings.h"
#include <algorithm>
#include <stdexcept>

namespace toy::kit {
namespace fs = std::filesystem;

std::string DirectorySettings::Value(const char* folder) const
{
    const auto it = overrides.find(folder);
    return it == overrides.end() ? DefinitionPaths::DefaultDirectory(folder) : it->second;
}

void DirectorySettings::Set(const char* folder, const std::string& value)
{
    if (std::ranges::find(DefinitionPaths::Folders, std::string_view(folder)) == std::end(DefinitionPaths::Folders))
    {
        throw std::invalid_argument("Unknown directory: " + std::string(folder));
    }
    if (value == DefinitionPaths::DefaultDirectory(folder))
    {
        overrides.erase(folder);
    }
    else
    {
        overrides[folder] = value;
    }
}

AssetManager::Directories DirectorySettings::Directories(const fs::path& root) const
{
    // 既定のフォルダ名はそのまま解決できるため、変更した相対パスだけをマウントに渡す。
    AssetManager::Directories dirs;
    for (auto folder : DefinitionPaths::Folders)
    {
        const auto value = Value(folder);
        const fs::path path(std::u8string(value.begin(), value.end()));
        if (value.find('\\') != std::string::npos || path.has_root_path() ||
            !DefinitionPaths::IsDirectoryPath(root, root / path))
        {
            throw std::invalid_argument("Invalid directory: " + std::string(folder));
        }
        if (value != DefinitionPaths::DefaultDirectory(folder))
        {
            dirs.emplace(folder, path);
        }
    }
    return dirs;
}

} // namespace toy::kit
