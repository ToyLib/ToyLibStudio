#include "KitStudio/DirectorySettings.h"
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
        throw std::invalid_argument("Unknown directory: " + std::string(folder));
    if (value == DefinitionPaths::DefaultDirectory(folder))
        overrides.erase(folder);
    else
        overrides[folder] = value;
}

AssetManager::Directories DirectorySettings::Directories(const fs::path& root) const
{
    // 既定のフォルダ名はそのまま解決できるため、変更した相対パスだけをマウントに渡す。
    AssetManager::Directories dirs;
    for (auto folder : DefinitionPaths::Folders)
    {
        const auto value = Value(folder);
        if (value == DefinitionPaths::DefaultDirectory(folder))
        {
            continue;
        }
        const fs::path path(std::u8string(value.begin(), value.end()));
        if (!path.has_filename() || path.has_root_path() || value.find_first_of("\\:") != std::string::npos ||
            value.find('\0') != std::string::npos || std::find(path.begin(), path.end(), "..") != path.end() ||
            std::find(path.begin(), path.end(), ".") != path.end())
        {
            throw std::invalid_argument("Invalid directory: " + std::string(folder));
        }
        auto target = root;
        for (const auto& part : path)
        {
            target /= part;
            if (fs::is_symlink(target))
            {
                throw std::invalid_argument("Symlink in directory: " + std::string(folder));
            }
            if (fs::exists(target) && !fs::is_directory(target))
            {
                throw std::invalid_argument("Not a directory: " + std::string(folder));
            }
        }
        dirs.emplace(folder, path);
    }
    return dirs;
}

} // namespace toy::kit
