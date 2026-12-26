#include "../JsonDocument.h"
#include "KitCore/ProjectPaths.h"
#include "EnvironmentJson.h"
#include "KitCore/DefinitionPaths.h"
#include "Engine/Core/Application.h"
#include "Asset/AssetManager.h"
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

std::vector<std::string> SceneEnvironment::Presets() const
{
    const auto& assets = *mApp.GetAssetManager();
    const auto dir = DefinitionPaths::SceneDirectory(assets, mSceneID);
    if (dir.empty())
    {
        return {};
    }
    return PresetNames(DefinitionPaths::ResolveMounted(assets, dir) / DefinitionPaths::Environments);
}

std::vector<std::string> SceneEnvironment::ListPresets(const DefinitionPaths& paths, const std::string& sceneID)
{
    if (paths.GameRoot().empty() || DefinitionPaths::SceneDirectory(sceneID).empty())
    {
        return {};
    }
    return PresetNames(paths.Directory(DefinitionPaths::Scenes) / sceneID / DefinitionPaths::Environments);
}

bool SceneEnvironment::CreatePreset(const std::string& id)
{
    if (!SupportsPresets() || id == "Default" || !DefinitionPaths::ValidId(id))
    {
        return false;
    }
    const auto dir = DefinitionPaths::SceneDirectory(*mApp.GetAssetManager(), mSceneID);
    if (dir.empty() || !SaveAs(dir + DefinitionPaths::Environments + "/" + id + ".json"))
    {
        return false;
    }
    mPresetID = id;
    return true;
}

bool SceneEnvironment::SwitchPreset(const std::string& id)
{
    if (!SupportsPresets())
    {
        return false;
    }
    if (id == mPresetID)
    {
        return true;
    }
    if (id == "Default")
    {
        if (mDefaultPath.empty())
        {
            // Environment.json がないシーンでも、編集開始時の状態へ戻せる。
            mPath.clear();
            mSource.clear();
            mSaved = *mInitial;
            Reset();
        }
        else if (!LoadFile(mDefaultPath))
        {
            return false;
        }
    }
    else
    {
        const auto ids = Presets();
        if (std::find(ids.begin(), ids.end(), id) == ids.end())
        {
            return false;
        }
        const auto& assets = *mApp.GetAssetManager();
        const auto path = DefinitionPaths::ResolveMounted(assets, DefinitionPaths::SceneDirectory(assets, mSceneID)) / DefinitionPaths::Environments / (id + ".json");
        if (!LoadFile(path.string()))
        {
            return false;
        }
    }
    mPresetID = id;
    return true;
}

void SceneEnvironment::InitFromCode(EnvironmentDesc settings)
{
    detail::ValidateEnvironment(settings);
    mCodeDefined = true;
    mInitial.reset();
    mSaved = std::move(settings);
    Reset();
}

bool SceneEnvironment::Reload()
{
    return LoadFile(mPath);
}

bool SceneEnvironment::LoadFile(const std::string& path)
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
        mSource = root.dump();
        mSaved = std::move(settings);
        mPath = path;
    }
    catch (const std::exception& e)
    {
        toy::LogError("Environment %s: %s", path.c_str(), e.what());
        return false;
    }
    Reset();
    return true;
}

namespace {
// Studio とゲームの各マウント内だけに新規作成する。途中のリンクもたどらない。
fs::path ResolveNewFile(const AssetManager& assets, const fs::path& file)
{
    const bool inStudio = *file.begin() == DefinitionPaths::Root;
    if (inStudio && !DefinitionPaths::IsManaged(assets))
    {
        return {};
    }
    auto path = inStudio ? assets.ResolvePath(DefinitionPaths::Root, {}) : fs::path(assets.GetAssetsPath());
    if (fs::is_symlink(path)) return {};
    const auto relative = DefinitionPaths::ResolveMounted(assets, file).lexically_relative(path);
    if (relative.empty())
    {
        return {};
    }
    for (const auto& part : relative)
    {
        if (part == ".." || part == ".")
        {
            return {};
        }
        path /= part;
        if (fs::is_symlink(path))
        {
            return {};
        }
    }
    return path;
}
} // namespace

bool SceneEnvironment::SaveAs(const std::string& relativePath, bool useAsCurrent)
{
    if (mCodeDefined)
    {
        return false;
    }
    try
    {
        fs::path file(relativePath);
        if (file.empty() || file.has_root_path() || !file.has_filename())
        {
            return false;
        }
        if (!file.has_extension())
        {
            file += ".json";
        }
        if (file.extension() != ".json")
        {
            return false;
        }

        const auto& manager = *mApp.GetAssetManager();
        const auto project = ProjectPaths::Base(manager);
        if (project.empty())
        {
            return false;
        }
        const auto path = ResolveNewFile(manager, file);
        if (path.empty())
        {
            return false;
        }

        const auto root = detail::EncodeEnvironment(mSettings);
        if (!detail::SaveJson(path, root))
        {
            return false;
        }
        // 別シーン用にコピーだけを作る場合は、編集中の保存先と変更判定の基準を維持する。
        if (!useAsCurrent)
        {
            return true;
        }
        mPath = path.string();
        if (file == DefinitionPaths::SceneDirectory(manager, mSceneID) + DefinitionPaths::EnvironmentFile)
        {
            mDefaultPath = mPath;
            mInitial.reset();
            mPresetID = "Default";
        }
        mSaved = mSettings;
        mSource = root.dump();
        return true;
    }
    catch (const std::exception& e)
    {
        toy::LogError("Environment Save As: %s", e.what());
        return false;
    }
}

bool SceneEnvironment::Save()
{
    try
    {
        const auto root = detail::EncodeEnvironment(mSettings);
        if (!detail::SaveJson(mPath, root, mSource))
        {
            return false;
        }
        mSaved = mSettings;
        mSource = root.dump();
        return true;
    }
    catch (const std::exception& e)
    {
        toy::LogError("Environment %s: %s", mPath.c_str(), e.what());
    }
    return false;
}

} // namespace toy::kit
