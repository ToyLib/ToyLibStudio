#include "../../JsonDocument.h"
#include "KitStudio/Settings/DirectorySettingsJson.h"
#include <cctype>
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

bool HasSettings(const fs::path& file)
{
    if (!DefinitionPaths::IsFilePath(file.parent_path(), file))
    {
        throw std::runtime_error("Invalid directory settings root");
    }
    const auto status = fs::symlink_status(file);
    if (status.type() == fs::file_type::not_found)
    {
        return false;
    }
    if (!fs::is_regular_file(status))
    {
        throw std::runtime_error("Invalid directory settings file: " + file.string());
    }
    return true;
}

nlohmann::json ReadSettings(const fs::path& file)
{
    std::ifstream input(file);
    if (!input)
    {
        throw std::runtime_error("Cannot open directory settings");
    }
    auto result = nlohmann::json::parse(input);
    return result;
}

DirectorySettings Decode(const nlohmann::json& data)
{
    if (!data.is_object() || (data.contains("directories") && !data.at("directories").is_object()))
    {
        throw std::invalid_argument("Expected a JSON object with an optional directories object");
    }
    DirectorySettings result;
    if (data.contains("directories"))
    {
        const auto& dirs = data.at("directories");
        for (auto folder : DefinitionPaths::Folders)
        {
            const auto it = dirs.find(Key(folder));
            if (it != dirs.end())
            {
                result.Set(folder, it->get<std::string>());
            }
        }
    }
    return result;
}
} // namespace

DirectorySettings LoadDirectorySettings(const fs::path& file)
{
    return HasSettings(file) ? Decode(ReadSettings(file)) : DirectorySettings{};
}

void CreateDirectorySettings(const fs::path& file)
{
    if (!DefinitionPaths::IsFilePath(file.parent_path(), file) || !detail::SaveJson(file, {{"directories", nlohmann::json::object()}}))
    {
        throw std::runtime_error("Cannot create " + file.string());
    }
}

void ResetInvalidDirectorySettings(const fs::path& file)
{
    if (!HasSettings(file))
    {
        throw std::runtime_error("Invalid settings destination");
    }
    std::ifstream input(file, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot read directory settings");
    }
    const std::string source(std::istreambuf_iterator<char>(input), {});
    if (input.bad())
    {
        throw std::runtime_error("Cannot read directory settings");
    }
    input.close();
    try
    {
        Decode(nlohmann::json::parse(source));
        throw std::runtime_error("Settings changed. Reload before editing.");
    }
    catch (const nlohmann::json::exception&) {}
    catch (const std::invalid_argument&) {}
    if (!detail::SaveJson(file, {{"directories", nlohmann::json::object()}}, false, [&] {
        std::ifstream current(file, std::ios::binary);
        return current && std::string(std::istreambuf_iterator<char>(current), {}) == source && !current.bad();
    }))
    {
        throw std::runtime_error("Cannot reset directory settings. Check for external changes.");
    }
}

struct DirectorySettingsDocument::Snapshot
{
    nlohmann::json data;
    DirectorySettings values;
};

DirectorySettingsDocument::DirectorySettingsDocument(const fs::path& path) : file(path)
{
    if (HasSettings(file))
    {
        auto data = ReadSettings(file);
        settings = Decode(data);
        original = std::make_shared<Snapshot>(Snapshot{std::move(data), settings});
    }
}

bool DirectorySettingsDocument::Dirty() const
{
    return original ? settings != original->values : settings != DirectorySettings{};
}

void DirectorySettingsDocument::Save()
{
    if (!DefinitionPaths::IsFilePath(file.parent_path(), file))
    {
        throw std::runtime_error("Invalid directory settings root");
    }
    settings.Directories(file.parent_path());
    const bool changed = Dirty();
    if (!original && !changed)
    {
        if (fs::exists(file) || fs::is_symlink(file))
        {
            throw std::runtime_error("Directory settings changed on disk. Reload before saving.");
        }
        return;
    }
    auto data = original ? original->data : nlohmann::json::object();
    if (changed)
    {
        for (auto folder : DefinitionPaths::Folders)
        {
            const auto value = settings.Value(folder);
            if (value != DefinitionPaths::DefaultDirectory(folder))
            {
                data["directories"][Key(folder)] = value;
            }
            else if (data.contains("directories"))
            {
                data["directories"].erase(Key(folder));
            }
        }
    }
    if (!detail::SaveJson(file, data, !original, [&] { return ReadSettings(file) == original->data; }, changed))
    {
        throw std::runtime_error("Cannot save directory settings. Check for external changes.");
    }
    original = std::make_shared<Snapshot>(Snapshot{std::move(data), settings});
}

} // namespace toy::kit
