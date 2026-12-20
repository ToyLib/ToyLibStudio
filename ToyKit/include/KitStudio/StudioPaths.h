#pragma once

#include "Asset/AssetManager.h"
#include <SDL3/SDL_filesystem.h>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace toy::kit {

//=============================================================================
// StudioPaths
//  ゲームと編集ツールが共有する、マウント先を基準としたパスを組み立てる。
//  Studio の利用可否は、対象のゲームのアセット構成に従う。
//=============================================================================
class StudioPaths
{
    using Path = std::filesystem::path;
public:
    static constexpr const char* Standard   { toy::Mount::ToyKit };
    static constexpr const char* Root       { toy::Mount::Studio };
    static constexpr const char* Characters { "Characters" };
    static constexpr const char* Font       { "Font" };
    static constexpr const char* Models     { "Models" };
    static constexpr const char* Terrain    { "Terrain" };
    static constexpr const char* Particles  { "Particles" };
    static constexpr const char* Captures   { "Captures" };
    static constexpr const char* Objects    { "Objects" };
    static constexpr const char* Textures   { "Textures" };
    static constexpr const char* BGM        { "BGM" };
    static constexpr const char* SE         { "SE" };
    static constexpr const char* Scenes     { "Scenes" };

    static constexpr const char* HUDs       { "HUDs" };
    static constexpr const char* Scenarios  { "Scenarios" };

    static constexpr const char* Folders[] = {
        Characters, Models, Terrain, Particles, Objects, Captures, Textures, BGM, SE, Scenes, HUDs, Scenarios
    };

    // ゲーム固有の Assets と Studio を兄弟ディレクトリとして登録する。
    static void MountProject(AssetManager& assets, const Path& game)
    {
        assets.Mount(toy::Mount::Assets, game / toy::Mount::Assets);
        assets.Mount(Standard, StandardRoot(game));
        // Xcode launches from the source tree. Binaries always live beside the executable.
        if (const char* base = SDL_GetBasePath())
        {
            assets.Mount(toy::Mount::Shaders, Path(base) / "ProjectShaders" / game.filename());
        }
        else
        {
            assets.Unmount(toy::Mount::Shaders);
        }
        assets.Mount(Root, game / Root, StudioPaths(game).mStudio.directories);
    }

    // Studio Config による導入前はゲーム内の Studio ツールも無効。
    static bool IsManaged(const AssetManager& assets)
    {
        std::error_code ec;
        return std::filesystem::is_directory(assets.ResolveLogicalPath(Root), ec);
    }

    // Studio/... の論理パスを結合する基点。未マウント時は既定のアセットルート。
    static Path Base(const AssetManager& assets)
    {
        return assets.ResolveLogicalPath(Root).parent_path();
    }

    // Studio を明示して参照する場合のマウント相対パス。
    // Studio のないゲームにも対応する探索には Relative / Directory を使う。
    static Path Folder(const char* name) { return Path(Root) / name; }
    static std::string Prefix(const char* name) { return Folder(name).generic_string() + "/"; }
    static Path Character(const std::string& id) { return Folder(Characters) / (id + ".json"); }
    static Path HUD(const std::string& id) { return Folder(HUDs) / (id + ".json"); }
    static Path Scene(const std::string& id) { return Folder(Scenes) / id; }
    static std::string Model(const Path& file) { return (Folder(Models) / file).generic_string(); }
    static std::string Texture(const Path& file) { return (Folder(Textures) / file).generic_string(); }
    static std::string SEPath(const Path& file) { return (Folder(SE) / file).generic_string(); }

    // Studio の定義ファイル名に使える ID。先頭は半角英字、以降は半角英数字と _ のみ。連続する _ は予約済み。
    static constexpr bool ValidId(std::string_view id)
    {
        constexpr auto letter = [](char c) { return ('A' <= c && c <= 'Z') || ('a' <= c && c <= 'z'); };
        if (id.empty() || !letter(id.front()) || id.find("__") != std::string_view::npos)
        {
            return false;
        }
        return std::all_of(id.begin(), id.end(), [letter](char c) {
            return letter(c) || ('0' <= c && c <= '9') || c == '_';
        });
    }

    // Game/<project> と同じ配布先の ToyKit/Assets。絶対パスで開いた Designer でも共通。
    static Path StandardRoot(const Path& game)
    {
        return game.parent_path().parent_path() / "ToyKit" / "Assets";
    }

    explicit StudioPaths(const Path& assets);
    // ToyKit/ は共通素材、Studio/ は設定を反映した保存先、それ以外は mAssets を基準に解決する。
    Path Resolve(const Path& logical) const
    {
        if (!logical.empty() && *logical.begin() == Standard)
        {
            const auto relative = logical.lexically_relative(Standard);
            if (logical == Standard)
            {
                return StandardRoot(mAssets);
            }
            if (std::find(relative.begin(), relative.end(), "..") != relative.end())
            {
                return {};
            }
            return StandardRoot(mAssets) / relative;
        }
        if (logical.empty() || *logical.begin() != Root)
        {
            return mAssets / logical;
        }
        if (logical == Root)
        {
            return mStudio.root;
        }
        return mStudio.Resolve(logical.lexically_relative(Root));
    }

    bool Enabled() const { return mEnabled; }
    Path Relative(const char* folder) const { return mEnabled ? Folder(folder) : Path(folder); }
    Path Directory(const char* folder) const { return Resolve(Relative(folder)); }

    // ゲーム選択時だけ作成する。参照するだけの実行環境では書き込まない。
    bool EnsureDirectories(std::error_code& ec) const
    {
        if (!mEnabled)
        {
            ec = std::make_error_code(std::errc::no_such_file_or_directory);
            return false;
        }
        for (auto name : Folders)
        {
            std::filesystem::create_directories(Directory(name), ec);
            if (ec)
            {
                return false;
            }
        }
        return true;
    }

    // 指定フォルダー以下を再帰的に検索し、論理パスを昇順で返す。
    // 拡張子はドット付きの小文字で指定する。空のリストなら全種類を対象にする。
    std::vector<std::string> Files(const char* folder, std::initializer_list<std::string_view> extensions) const
    {
        namespace fs = std::filesystem;
        std::vector<std::string> result;
        if (mAssets.empty())
        {
            return result;
        }
        std::error_code ec;
        const auto dir = folder ? Directory(folder) : mAssets;
        for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end; it.increment(ec))
        {
            if (!it->is_regular_file(ec))
            {
                continue;
            }
            auto ext = it->path().extension().string();
            for (auto& c : ext)
            {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            if (std::find(extensions.begin(), extensions.end(), ext) == extensions.end())
            {
                continue;
            }
            const auto relative = it->path().lexically_relative(dir);
            const auto text = (folder ? Relative(folder) / relative : relative).generic_u8string();
            result.emplace_back(reinterpret_cast<const char*>(text.data()), text.size());
        }
        std::sort(result.begin(), result.end());
        return result;
    }

    // 定義ファイルの探索と分け、素材選択時だけ標準セットも列挙する。
    std::vector<std::string> AssetFiles(const char* folder, std::initializer_list<std::string_view> extensions) const
    {
        // ゲーム独自のフォントは従来どおり Assets 以下を探索する。
        const bool font = folder && std::string_view(folder) == Font;
        auto result = font ? StudioPaths(mAssets / "Assets").Files(nullptr, extensions) : Files(folder, extensions);
        if (!mEnabled || !folder)
        {
            return result;
        }
        const StudioPaths standard(StandardRoot(mAssets));
        for (const auto& file : standard.Files(folder, extensions))
        {
            result.emplace_back(std::string(Standard) + "/" + file);
        }
        std::sort(result.begin(), result.end());
        return result;
    }

    // Stage・ObjectDesigner・CharacterDesigner の候補とシーンの静的オブジェクト登録で共有する。
    // 相対パスが配置 ID にもなるため、Mesh::Load が受け付ける形式だけを列挙する。
    std::vector<std::string> Meshes(const char* folder) const
    {
        return AssetFiles(folder, {".glb", ".gltf"});
    }

private:
    Path mAssets;
    AssetManager::MountPoint mStudio;
    bool mEnabled { false };
};

} // namespace toy::kit
