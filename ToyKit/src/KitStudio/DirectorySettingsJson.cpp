#include "../JsonDocument.h"
#include "KitStudio/DirectorySettingsJson.h"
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

DirectorySettings Decode(const nlohmann::json& data)
{
    DirectorySettings result;
    if (data.contains("directories"))
    {
        const auto& dirs = data.at("directories");
        for (auto folder : DefinitionPaths::Folders)
        {
            const auto it = dirs.find(Key(folder));
            if (it != dirs.end())
                result.Set(folder, it->get<std::string>());
        }
    }
    return result;
}
} // namespace

DirectorySettings LoadDirectorySettings(const fs::path& file)
{
    return fs::exists(file) ? Decode(ReadSettings(file)) : DirectorySettings{};
}

void CreateDirectorySettings(const fs::path& file)
{
    if (!detail::SaveJson(file, {{"directories", nlohmann::json::object()}}))
        throw std::runtime_error("Cannot create " + file.string());
}

struct DirectorySettingsDocument::Snapshot
{
    nlohmann::json data;
    DirectorySettings values;
};

DirectorySettingsDocument::DirectorySettingsDocument(const fs::path& path) : file(path)
{
    if (fs::exists(file))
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
    settings.Directories(file.parent_path());
    const bool changed = Dirty();
    if (!original && !changed)
    {
        if (fs::exists(file) || fs::is_symlink(file))
            throw std::runtime_error("Directory settings changed on disk. Reload before saving.");
        return;
    }
    auto data = original ? original->data : nlohmann::json::object();
    if (changed)
    {
        for (auto folder : DefinitionPaths::Folders)
        {
            const auto value = settings.Value(folder);
            if (value != DefinitionPaths::DefaultDirectory(folder))
                data["directories"][Key(folder)] = value;
            else if (data.contains("directories"))
                data["directories"].erase(Key(folder));
        }
    }
    if (!detail::SaveJson(file, data, !original, [&] { return ReadSettings(file) == original->data; }, changed))
        throw std::runtime_error("Cannot save directory settings. Check for external changes.");
    original = std::make_shared<Snapshot>(Snapshot{std::move(data), settings});
}

} // namespace toy::kit
