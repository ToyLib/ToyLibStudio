#pragma once
#include <filesystem>
#include <string>
#include <unordered_map>
#include <utility>

namespace toy {

namespace Mount {
inline constexpr char Assets[] = "Assets";
inline constexpr char Definitions[] = "Definitions";
inline constexpr char ToyKit[] = "ToyKit";
inline constexpr char Shaders[] = "Shaders";
} // namespace Mount

// 論理パスと物理ディレクトリの対応だけを管理する。変更の有無を呼び出し側に返し、
// 該当マウントのキャッシュを無効化する判断は AssetManager に任せる。
class AssetMountTable
{
public:
    using Directories = std::unordered_map<std::string, std::filesystem::path>;
    struct MountPoint
    {
        std::filesystem::path root;
        Directories directories;
        std::filesystem::path Resolve(const std::filesystem::path& relative) const;
    };
    const MountPoint* Find(const std::string& name) const
    {
        const auto it = mRoots.find(name);
        return it == mRoots.end() ? nullptr : &it->second;
    }
    bool Mount(const std::string& name, const std::filesystem::path& root, Directories directories);
    bool Unmount(const std::string& name);
    std::string Relative(const std::string& name, const std::string& path) const;
    std::filesystem::path ResolvePath(const std::string& name, const std::filesystem::path& path) const;
    std::pair<std::string, std::string> SplitPath(const std::string& logical) const;
    std::filesystem::path ResolveLogicalPath(const std::filesystem::path& logical) const;

private:
    std::unordered_map<std::string, MountPoint> mRoots {{toy::Mount::Assets, {"Game/Assets", {}}}};
};

} // namespace toy
