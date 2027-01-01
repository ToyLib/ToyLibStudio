#include "KitScene/Environment/EnvironmentDocument.h"
#include "../../JsonDocument.h"
#include "EnvironmentJson.h"
#include "Utils/Log.h"
#include <algorithm>
#include <filesystem>
#include <fstream>

namespace toy::kit {

namespace {
namespace fs = std::filesystem;

std::vector<std::string> PresetNames(const fs::path& dir)
{
    std::vector<std::string> ids{"Default"};
    std::error_code ec;
    if (fs::is_symlink(dir, ec))
    {
        return ids;
    }
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
    {
        const auto& file = it->path();
        if (file.extension() != ".json" || it->is_symlink(ec) || !it->is_regular_file(ec))
        {
            continue;
        }
        auto id = file.stem().string();
        if (id != "Default" && DefinitionPaths::ValidId(id))
        {
            ids.push_back(std::move(id));
        }
    }
    std::sort(ids.begin() + 1, ids.end());
    return ids;
}
} // namespace

EnvironmentDocument::EnvironmentDocument(DefinitionPaths mounted, std::string sceneID, EnvironmentDesc initial)
    : paths(std::move(mounted)), mSceneID(!DefinitionPaths::ValidId(sceneID) ? "" : std::move(sceneID)),
      mCurrent{{}, {}, std::move(initial)}
{
}

bool EnvironmentDocument::Open(const std::string& path)
{
    if (!LoadFile(path))
    {
        return false;
    }
    mPresetID = "Default";
    return true;
}

std::vector<std::string> EnvironmentDocument::Presets() const
{
    return ListPresets(paths, mSceneID);
}

std::vector<std::string> EnvironmentDocument::ListPresets(const DefinitionPaths& paths, const std::string& sceneID)
{
    if (paths.DataRoot().empty() || !DefinitionPaths::ValidId(sceneID))
    {
        return {};
    }
    return PresetNames(paths.Resolve(DefinitionPaths::EnvironmentPresets(sceneID)));
}

bool EnvironmentDocument::CreatePreset(const std::string& id, const EnvironmentDesc& settings)
{
    if (!SupportsPresets() || id == "Default" || !DefinitionPaths::ValidId(id))
    {
        return false;
    }
    return SaveAs(DefinitionPaths::EnvironmentPreset(mSceneID, id).generic_string(), settings);
}

bool EnvironmentDocument::LoadNamedPreset(const std::string& id)
{
    const auto path = paths.Source(DefinitionPaths::EnvironmentPreset(mSceneID, id));
    if (!LoadFile(path.string()))
    {
        return false;
    }
    mPresetID = id;
    return true;
}

bool EnvironmentDocument::Reload()
{
    return LoadFile(mCurrent.path);
}

bool EnvironmentDocument::LoadFile(const std::string& path)
{
    // 全項目の検証が済むまではプレビュー中の環境に触れない。
    try
    {
        if (!paths.IsSceneDestination(path, DefinitionPaths::SceneFile::Environment))
        {
            return false;
        }
        std::ifstream in(path);
        if (!in)
        {
            return false;
        }
        const auto root = nlohmann::json::parse(in);
        auto settings = detail::DecodeEnvironment(root);
        mCurrent.source = root.dump();
        mCurrent.settings = std::move(settings);
        mCurrent.path = path;
    }
    catch (const std::exception& e)
    {
        toy::LogError("Environment %s: %s", path.c_str(), e.what());
        return false;
    }
    return true;
}

bool EnvironmentDocument::SaveAs(const std::string& relativePath, const EnvironmentDesc& settings)
{
    try
    {
        const fs::path file(relativePath);
        const auto path = paths.SceneDestination(file, DefinitionPaths::SceneFile::Environment);
        if (path.empty())
        {
            return false;
        }

        const auto root = detail::EncodeEnvironment(settings);
        if (!detail::SaveJson(path, root))
        {
            return false;
        }
        mCurrent.path = path.string();
        mPresetID = DefinitionPaths::EnvironmentPresetId(mSceneID, file);
        mCurrent.settings = settings;
        mCurrent.source = root.dump();
        return true;
    }
    catch (const std::exception& e)
    {
        toy::LogError("Environment Save As: %s", e.what());
        return false;
    }
}

bool EnvironmentDocument::Save(const EnvironmentDesc& settings)
{
    try
    {
        const auto root = detail::EncodeEnvironment(settings);
        if (!paths.IsSceneDestination(mCurrent.path, DefinitionPaths::SceneFile::Environment))
        {
            return false;
        }
        if (!detail::SaveJson(mCurrent.path, root, mCurrent.source))
        {
            return false;
        }
        mCurrent.settings = settings;
        mCurrent.source = root.dump();
        return true;
    }
    catch (const std::exception& e)
    {
        toy::LogError("Environment %s: %s", mCurrent.path.c_str(), e.what());
    }
    return false;
}

std::vector<EnvironmentDocument> EnvironmentDocument::LoadPresets(const DefinitionPaths& paths, const std::string& id)
{
    std::vector<EnvironmentDocument> result;
    for (const auto& name : EnvironmentDocument::ListPresets(paths, id))
    {
        if (name == "Default")
        {
            continue;
        }
        EnvironmentDocument document(paths, id, {});
        if (document.LoadNamedPreset(name))
        {
            result.push_back(std::move(document));
        }
        else
        {
            toy::LogError("Cannot load environment preset %s", name.c_str());
        }
    }
    return result;
}

std::optional<EnvironmentDocument> LoadSceneEnvironment(const DefinitionPaths& paths, const std::string& id)
{
    const auto file = paths.Source(DefinitionPaths::ScenePath(id, DefinitionPaths::SceneFile::Environment));
    std::error_code ec;
    if (file.empty() || !std::filesystem::exists(file, ec))
    {
        return std::nullopt;
    }
    EnvironmentDocument document(paths, id, {});
    if (document.Open(file.string()))
    {
        return document;
    }
    toy::LogError("Failed to load environment %s", file.string().c_str());
    return std::nullopt;
}

} // namespace toy::kit
