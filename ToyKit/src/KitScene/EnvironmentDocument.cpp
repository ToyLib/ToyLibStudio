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
      mInitial(initial), mCurrent{{}, {}, std::move(initial)}
{
}

bool EnvironmentDocument::Open(const std::string& path)
{
    if (!LoadFile(path)) return false;
    mDefaultPath = path;
    mInitial.reset();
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
    return PresetNames(paths.Resolve(DefinitionPaths::Scene(sceneID)) / DefinitionPaths::Environments);
}

bool EnvironmentDocument::CreatePreset(const std::string& id, const EnvironmentDesc& settings)
{
    if (!SupportsPresets() || id == "Default" || !DefinitionPaths::ValidId(id))
    {
        return false;
    }
    const auto dir = DefinitionPaths(mAssets).SceneDirectory(mSceneID);
    if (dir.empty() || !SaveAs(dir + DefinitionPaths::Environments + "/" + DefinitionPaths::JsonFile(id).generic_string(), settings))
    {
        return false;
    }
    mPresetID = id;
    return true;
}

bool EnvironmentDocument::LoadNamedPreset(const std::string& id)
{
    const auto path = DefinitionPaths(mAssets).Resolve(DefinitionPaths::Scene(mSceneID)) /
                      DefinitionPaths::Environments / DefinitionPaths::JsonFile(id);
    if (!LoadFile(path.string())) return false;
    mPresetID = id;
    return true;
}

bool EnvironmentDocument::OpenPresetForEditing(const std::string& id)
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
            mCurrent.path.clear();
            mCurrent.source.clear();
            mCurrent.settings = *mInitial;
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
        return LoadNamedPreset(id);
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

namespace {
// Studio とゲームの各マウント内だけに新規作成する。途中のリンクもたどらない。
fs::path ResolveNewFile(const AssetManager& assets, const fs::path& file)
{
    const DefinitionPaths paths(assets);
    if (*file.begin() != DefinitionPaths::Root || paths.DataRoot().empty())
    {
        return {};
    }
    auto path = paths.DataRoot();
    if (fs::is_symlink(path)) return {};
    const auto relative = paths.Resolve(file).lexically_relative(path);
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

bool EnvironmentDocument::SaveAs(const std::string& relativePath, const EnvironmentDesc& settings, bool useAsCurrent)
{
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

        const auto& manager = mAssets;
        const auto path = ResolveNewFile(manager, file);
        if (path.empty())
        {
            return false;
        }

        const auto root = detail::EncodeEnvironment(settings);
        if (!detail::SaveJson(path, root))
        {
            return false;
        }
        // 別シーン用にコピーだけを作る場合は、編集中の保存先と変更判定の基準を維持する。
        if (!useAsCurrent)
        {
            return true;
        }
        mCurrent.path = path.string();
        if (file == DefinitionPaths(manager).SceneDirectory(mSceneID) + DefinitionPaths::EnvironmentFile)
        {
            mDefaultPath = mCurrent.path;
            mInitial.reset();
            mPresetID = "Default";
        }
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
