#pragma once

#include "Asset/AssetManager.h"
#include <SDL3/SDL_filesystem.h>
#include <filesystem>

namespace toy::kit {

// 作品の Assets と共通素材、実行ファイル側のシェーダーを登録する。
class ProjectPaths
{
    using Path = std::filesystem::path;

public:
    static Path StandardRoot(const Path& workspace)
    {
        return workspace / "ToyKit" / "Assets";
    }

    static AssetMountTable CreateMounts(const Path& game)
    {
        AssetMountTable mounts;
        mounts.Mount(toy::Mount::Assets, game / toy::Mount::Assets, {});
        mounts.Mount(toy::Mount::ToyKit, StandardRoot(game.parent_path().parent_path()), {});
        if (const char* base = SDL_GetBasePath())
        {
            mounts.Mount(toy::Mount::Shaders, Path(base) / "ProjectShaders" / game.filename(), {});
        }
        return mounts;
    }

    static void Apply(AssetManager& assets, const AssetMountTable& mounts)
    {
        for (const auto* name : {toy::Mount::Assets, toy::Mount::ToyKit, toy::Mount::Shaders, toy::Mount::Definitions})
        {
            if (const auto* mount = mounts.Find(name))
            {
                assets.Mount(name, mount->root, mount->directories);
            }
            else
            {
                assets.Unmount(name);
            }
        }
    }

    static void Mount(AssetManager& assets, const Path& game)
    {
        Apply(assets, CreateMounts(game));
    }

    // 作品ルート。定義データの有無や編集先の変更に影響されない。
    static Path Base(const AssetManager& assets)
    {
        return assets.ResolvePath(toy::Mount::Assets, {}).parent_path();
    }
};

} // namespace toy::kit
