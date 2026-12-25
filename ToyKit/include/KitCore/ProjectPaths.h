#pragma once

#include "Asset/AssetManager.h"
#include "Engine/Runtime/ResourceRoot.h"
#include <filesystem>

namespace toy::kit {

// 作品の Assets と共通素材、実行ファイル側のシェーダーを登録する。
// Scripts は Base(assets) / "Scripts" から読み、素材検索には含めない。
class ProjectPaths
{
    using Path = std::filesystem::path;

public:
    static void Mount(AssetManager& assets, const Path& game)
    {
        assets.Mount(toy::Mount::Assets, game / toy::Mount::Assets);
        assets.Mount(toy::Mount::ToyKit, StandardRoot(game));
        assets.Mount(toy::Mount::Shaders, resources::ExecutableDirectory() / "ProjectShaders" / game.filename());
    }

    // 作品ルート。KitGear の有無や編集先の変更に影響されない。
    static Path Base(const AssetManager& assets)
    {
        return assets.ResolvePath(toy::Mount::Assets, {}).parent_path();
    }

    // Game/<project> と同じ配布先の ToyKit/Assets。絶対パスで開いた Designer でも共通。
    static Path StandardRoot(const Path& game)
    {
        return game.parent_path().parent_path() / "ToyKit" / "Assets";
    }
};

} // namespace toy::kit
