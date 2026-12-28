#include "Asset/AssetMountTable.h"
#include <algorithm>
#include <stdexcept>

namespace toy {

std::filesystem::path AssetMountTable::MountPoint::Resolve(const std::filesystem::path& relative) const
{
    if (relative.empty())
    {
        return root;
    }
    if (directories.empty())
    {
        return root / relative;
    }
    auto part = relative.begin();
    const auto dir = directories.find(part->string());
    if (dir == directories.end())
    {
        return root / relative;
    }
    auto result = root / dir->second;
    while (++part != relative.end())
    {
        result /= *part;
    }
    return result;
}

bool AssetMountTable::Mount(const std::string& name, const std::filesystem::path& root, Directories directories)
{
    if (name.empty() || name == "." || name == ".." || name.find_first_of("/\\:") != std::string::npos)
    {
        throw std::invalid_argument("Invalid mount name: " + name);
    }
    if (auto it = mRoots.find(name); it != mRoots.end() && it->second.root == root && it->second.directories == directories)
    {
        return false;
    }

    mRoots[name] = {root, std::move(directories)};
    return true;
}

bool AssetMountTable::Unmount(const std::string& name)
{
    if (name == Mount::Assets)
    {
        throw std::invalid_argument("Cannot remove the Assets mount");
    }
    if (!mRoots.contains(name))
    {
        return false;
    }
    mRoots.erase(name);
    return true;
}

std::string AssetMountTable::Relative(const std::string& mount, const std::string& path) const
{
    if (!mRoots.contains(mount))
    {
        throw std::invalid_argument("Unknown asset mount: " + mount);
    }
    // 区切り文字と "." を揃える。ディレクトリ変換やシンボリックリンクの意味を
    // 変えないよう、親を指す ".." は実際のファイル解決まで残す。
    auto portable = path;
    std::replace(portable.begin(), portable.end(), '\\', '/');
    const std::filesystem::path input(portable);
    if (input.has_root_path())
    {
        throw std::invalid_argument("Expected a mount-relative asset path: " + path);
    }
    std::filesystem::path result;
    for (const auto& part : input)
    {
        if (part != ".")
        {
            result /= part;
        }
    }
    return result.generic_string();
}

std::filesystem::path AssetMountTable::ResolvePath(const std::string& name, const std::filesystem::path& path) const
{
    const std::filesystem::path relative = Relative(name, path.generic_string());
    if (name == Mount::ToyKit && std::find(relative.begin(), relative.end(), "..") != relative.end())
    {
        return {};
    }
    return mRoots.at(name).Resolve(relative);
}

std::pair<std::string, std::string> AssetMountTable::SplitPath(const std::string& logical) const
{
    const auto separator = logical.find_first_of("/\\");
    auto name = logical.substr(0, separator);
    if (!mRoots.contains(name))
    {
        // 未登録の予約名を Assets 配下の同名フォルダーとして扱わない。
        if (name == Mount::Definitions || name == Mount::ToyKit)
        {
            return {};
        }
        return {Mount::Assets, logical};
    }
    return {std::move(name), separator == std::string::npos ? std::string{} : logical.substr(separator + 1)};
}

std::filesystem::path AssetMountTable::ResolveLogicalPath(const std::filesystem::path& logical) const
{
    if (logical.empty() || logical.is_absolute())
    {
        return logical;
    }
    const auto [mount, path] = SplitPath(logical.generic_string());
    if (mount.empty())
    {
        return {};
    }
    return ResolvePath(mount, path);
}

} // namespace toy
