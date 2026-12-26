#include "../JsonDocument.h"
#include "KitStudio/DirectorySettings.h"
#include <fstream>
#include <stdexcept>

namespace toy::kit {
namespace fs = std::filesystem;
namespace {
std::string Key(std::string name)
{
    for (auto& c : name)
    {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return name;
}

nlohmann::json ReadSettings(const fs::path& file)
{
    std::ifstream input(file);
    if (!input)
    {
        throw std::runtime_error("Cannot open directory settings");
    }
    auto result = nlohmann::json::parse(input);
    if (!result.is_object() || (result.contains("directories") && !result.at("directories").is_object()))
    {
        throw std::invalid_argument("Expected a JSON object with an optional directories object");
    }
    return result;
}
}

void DirectorySettings::Create(const fs::path& file)
{
    if (!detail::SaveJson(file, {{"directories", nlohmann::json::object()}}))
        throw std::runtime_error("Cannot create " + file.string());
}

DirectorySettings::DirectorySettings(const fs::path& settingsFile)
    : file(settingsFile), existed(fs::exists(file))
{
    // 保存時の競合検出用に読み込み時の内容を残し、編集は data にだけ反映する。
    original = existed ? ReadSettings(file) : nlohmann::json::object();
    data = original;
}

std::string DirectorySettings::Value(const char* folder) const
{
    const auto key = Key(folder);
    if (data.contains("directories") && data.at("directories").contains(key))
    {
        return data.at("directories").at(key).get<std::string>();
    }
    return DefinitionPaths::DefaultDirectory(folder);
}

void DirectorySettings::Set(const char* folder, const std::string& value)
{
    if (value != DefinitionPaths::DefaultDirectory(folder))
    {
        data["directories"][Key(folder)] = value;
    }
    else if (data.contains("directories"))
    {
        data["directories"].erase(Key(folder));
        if (data["directories"].empty() && !original.contains("directories"))
        {
            data.erase("directories");
        }
    }
}

void DirectorySettings::Reset()
{
    for (auto folder : DefinitionPaths::Folders)
    {
        Set(folder, DefinitionPaths::DefaultDirectory(folder));
    }
}

AssetManager::Directories DirectorySettings::Directories() const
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
            throw std::invalid_argument("Invalid directory: " + Key(folder));
        }
        auto target = file.parent_path();
        for (const auto& part : path)
        {
            target /= part;
            if (fs::is_symlink(target))
            {
                throw std::invalid_argument("Symlink in directory: " + Key(folder));
            }
            if (fs::exists(target) && !fs::is_directory(target))
            {
                throw std::invalid_argument("Not a directory: " + Key(folder));
            }
        }
        dirs.emplace(folder, path);
    }
    return dirs;
}

void DirectorySettings::Save()
{
    Directories();
    if (!existed && !Dirty())
    {
        if (fs::exists(file) || fs::is_symlink(file))
            throw std::runtime_error("directory settings changed on disk. Reload before saving.");
        return;
    }
    if (!detail::SaveJson(file, data, !existed, [&] { return ReadSettings(file) == original; }, Dirty()))
        throw std::runtime_error("Cannot save directory settings. Check for external changes.");
    original = data;
    existed = true;
}

} // namespace toy::kit
