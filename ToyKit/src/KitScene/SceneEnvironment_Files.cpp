#include "KitCore/ProjectPaths.h"
#include "EnvironmentJson.h"
#include "KitScene/SceneDesc.h"
#include "KitStudio/StudioPaths.h"
#include "Engine/Core/Application.h"
#include "Asset/AssetManager.h"
#include "Utils/Log.h"
#include <algorithm>
#include <filesystem>
#include <fstream>

namespace toy::kit {

std::vector<std::string> SceneEnvironment::Presets() const
{
    return ListPresets(ProjectPaths::Base(*mApp.GetAssetManager()).string(), mSceneID);
}

std::vector<std::string> SceneEnvironment::ListPresets(const std::string& assets, const std::string& sceneID)
{
    namespace fs = std::filesystem;
    const auto directory = SceneDirectory(sceneID, assets);
    if (directory.empty() || assets.empty())
    {
        return {};
    }
    std::vector<std::string> ids{"Default"};
    const auto dir = StudioPaths(assets).Resolve(directory) / "Environments";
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
        if (id != "Default" && StudioPaths::ValidId(id))
        {
            ids.push_back(std::move(id));
        }
    }
    std::sort(ids.begin() + 1, ids.end());
    return ids;
}

bool SceneEnvironment::CreatePreset(const std::string& id)
{
    if (!SupportsPresets() || id == "Default" || !StudioPaths::ValidId(id))
    {
        return false;
    }
    const auto dir = SceneDirectory(mSceneID, ProjectPaths::Base(*mApp.GetAssetManager()).string());
    if (!SaveAs(dir + "Environments/" + id + ".json"))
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
        const auto assets = ProjectPaths::Base(*mApp.GetAssetManager()).string();
        const auto path = mApp.GetAssetManager()->ResolveLogicalPath(SceneDirectory(mSceneID, assets)) / "Environments" / (id + ".json");
        if (!LoadFile(path.string()))
        {
            return false;
        }
    }
    mPresetID = id;
    return true;
}

bool SceneEnvironment::HasUnsavedChanges()
{
    SyncLights();
    return detail::EncodeEnvironment(mSettings) != detail::EncodeEnvironment(mSaved);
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
namespace fs = std::filesystem;

// Studio とゲームの各マウント内だけに新規作成する。途中のリンクもたどらない。
fs::path ResolveNewFile(const AssetManager& assets, const fs::path& file, const fs::path& studio)
{
    auto path = *file.begin() == StudioPaths::Root ? studio : fs::path(assets.GetAssetsPath());
    const auto relative = assets.ResolveLogicalPath(file).lexically_relative(path);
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
        const auto studio = ProjectPaths::Base(manager);
        if (studio.empty())
        {
            return false;
        }
        const auto path = ResolveNewFile(manager, file, studio);
        if (path.empty())
        {
            return false;
        }

        SyncLights();
        const auto root = detail::EncodeEnvironment(mSettings);
        detail::DecodeEnvironment(root);
        if (!JsonHelper::CreateNewFile(path, root))
        {
            return false;
        }
        // 別シーン用にコピーだけを作る場合は、編集中の保存先と変更判定の基準を維持する。
        if (!useAsCurrent)
        {
            return true;
        }
        mPath = path.string();
        if (file == SceneDirectory(mSceneID, studio.string()) + "Environment.json")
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
    SyncLights();
    try
    {
        std::ifstream in(mPath);
        if (!in)
        {
            return false;
        }
        auto root = nlohmann::json::parse(in);
        in.close();
        // 読み込み後に外部で変更された設定を上書きしない。空白や改行の違いは比較から除く。
        if (root.dump() != mSource)
        {
            return false;
        }
        root.merge_patch(detail::EncodeEnvironment(mSettings));
        detail::DecodeEnvironment(root);
        if (!JsonHelper::ReplaceWithBackup(mPath, root))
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
