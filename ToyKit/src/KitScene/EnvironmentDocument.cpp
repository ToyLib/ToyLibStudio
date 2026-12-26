#include "KitScene/EnvironmentDocument.h"
#include "../JsonDocument.h"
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

EnvironmentDocument::EnvironmentDocument(const AssetManager& assets, std::string sceneID, EnvironmentDesc initial)
    : mAssets(assets), mSceneID(!DefinitionPaths::ValidId(sceneID) ? "" : std::move(sceneID)),
      mCurrent{{}, {}, std::move(initial)}
{
}

bool EnvironmentDocument::Open(const std::string& path)
{
    if (!LoadFile(path)) return false;
    mPresetID = "Default";
    return true;
}

std::vector<std::string> EnvironmentDocument::Presets() const
{
    return ListPresets(DefinitionPaths(mAssets), mSceneID);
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
    const auto path = DefinitionPaths(mAssets).Resolve(DefinitionPaths::EnvironmentPreset(mSceneID, id));
    if (!LoadFile(path.string())) return false;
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
        const auto path = DefinitionPaths(mAssets).SceneDestination(file, DefinitionPaths::SceneFile::Environment);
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
        if (!DefinitionPaths(mAssets).IsSceneDestination(mCurrent.path, DefinitionPaths::SceneFile::Environment)) return false;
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

} // namespace toy::kit
