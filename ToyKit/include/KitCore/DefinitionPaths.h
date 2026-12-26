#pragma once

#include "KitCore/ProjectPaths.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace toy::kit {

//=============================================================================
// DefinitionPaths
//  ゲームと編集ツールが共有する、マウント先を基準としたパスを組み立てる。
//  作品ごとに指定された定義ルートとフォルダー割り当てを保持する。
//=============================================================================
class DefinitionPaths
{
    using Path = std::filesystem::path;
public:
    static constexpr const char* Standard   { toy::Mount::ToyKit };
    static constexpr const char* Root       { toy::Mount::Definitions };
    static constexpr const char* Characters { "Characters" };
    static constexpr const char* Font       { "Font" };
    static constexpr const char* Models     { "Models" };
    static constexpr const char* Terrain    { "Terrain" };
    static constexpr const char* Projectiles { "Projectiles" };
    static constexpr const char* Particles  { "Particles" };
    static constexpr const char* Captures   { "Captures" };
    static constexpr const char* Objects    { "Objects" };
    static constexpr const char* Textures   { "Textures" };
    static constexpr const char* BGM        { "BGM" };
    static constexpr const char* SE         { "SE" };
    static constexpr const char* Scenes     { "Scenes" };

    static constexpr const char* HUDs       { "HUDs" };
    static constexpr const char* Scenarios  { "Scenarios" };

    static constexpr const char* StateGraphs = "StateGraphs";
    static constexpr const char* BehaviorOverrides = "BehaviorOverrides";
    static constexpr const char* BehaviorScripts = "BehaviorScripts";
    static constexpr const char* GameBehaviorScripts = "GameBehaviorScripts";
    static constexpr const char* ProjectileScripts = "ProjectileScripts";

    static constexpr const char* DefaultDirectory(const char* folder)
    {
        if (std::string_view(folder) == BehaviorScripts) return "Scripts/Behaviors";
        if (std::string_view(folder) == GameBehaviorScripts) return "Scripts/GameBehaviors";
        if (std::string_view(folder) == ProjectileScripts) return "Scripts/Projectiles";
        return folder;
    }

    static constexpr const char* Folders[] = {
        Characters, Models, Terrain, Particles, Objects, Captures, Textures, BGM, SE, Scenes, HUDs, Scenarios,
        StateGraphs, BehaviorOverrides, BehaviorScripts, GameBehaviorScripts, Projectiles, ProjectileScripts
    };

    // 物理ルートと論理フォルダーの割り当ては作品側が決める。
    using Config = AssetManager::MountPoint;
    DefinitionPaths(const Path& game, Config config)
        : mAssets(game), mDefinitions(std::move(config))
    {
        for (auto folder : {BehaviorScripts, GameBehaviorScripts, ProjectileScripts})
            mDefinitions.directories.try_emplace(folder, DefaultDirectory(folder));
        std::error_code ec;
        mEnabled = !mDefinitions.root.empty() && std::filesystem::is_directory(mDefinitions.root, ec);
    }

    explicit DefinitionPaths(const AssetManager& assets)
        : DefinitionPaths(ProjectPaths::Base(assets), Mounted(assets)) {}

    void Mount(AssetManager& assets) const
    {
        ProjectPaths::Mount(assets, mAssets);
        if (mDefinitions.root.empty()) assets.Unmount(Root);
        else assets.Mount(Root, mDefinitions.root, mDefinitions.directories);
    }

    static constexpr const char* LayoutFile = "Layout.json";
    static constexpr const char* EnvironmentFile = "Environment.json";
    static constexpr const char* AudioFile = "Audio.json";
    static constexpr const char* PhasesFile = "Phases.json";
    static constexpr const char* HudAssignmentFile = "HUD.json";
    static constexpr const char* Environments = "Environments";
    // 定義ルートを指定した作品だけがシーンファイルを持つ。初回保存前も同じ場所を使う。
    std::string SceneDirectory(const std::string& id) const
    {
        if (mDefinitions.root.empty() || !ValidId(id)) return {};
        return Scene(id).generic_string() + "/";
    }

    static Path Defaults() { return Folder("Defaults.json"); }
    static Path Flow() { return Folder("GameFlow.json"); }
    static Path Events() { return Folder("Events.json"); }
    static Path Difficulty() { return Folder("Difficulty.json"); }
    static constexpr const char* Generated = "Generated";
    static Path CharacterAPI() { return Folder(Generated) / "CharacterAPI.json"; }
    static Path BehaviorAPI() { return Folder(Generated) / "BehaviorAPI.lua"; }
    static Path JsonFile(const std::string& id) { return id + ".json"; }
    static Path Graph(const std::string& id) { return Folder(StateGraphs) / JsonFile(id); }
    static Path Override(const std::string& id) { return Folder(BehaviorOverrides) / JsonFile(id); }
    static Path Capture(const std::string& id) { return Folder(Captures) / JsonFile(id); }
    static Path StandardCapture(const std::string& id) { return Path(Standard) / "Templates" / Captures / JsonFile(id); }
    static Path StandardBehaviors() { return Path(Standard) / "Behaviors"; }

    // 定義データを明示して参照する場合のマウント相対パス。
    // 定義データのないゲームにも対応する探索には Relative / Directory を使う。
    static Path Folder(const char* name) { return Path(Root) / name; }
    static std::string Prefix(const char* name) { return Folder(name).generic_string() + "/"; }
    static Path TerrainFile(const std::string& id) { return Folder(Terrain) / (id + ".terrain.json"); }
    static Path Character(const std::string& id) { return Folder(Characters) / JsonFile(id); }
    static Path Projectile(const std::string& id) { return Folder(Projectiles) / JsonFile(id); }
    static Path HUD(const std::string& id) { return Folder(HUDs) / JsonFile(id); }
    static Path Scene(const std::string& id) { return Folder(Scenes) / id; }
    static std::string Model(const Path& file) { return (Folder(Models) / file).generic_string(); }
    static std::string Texture(const Path& file) { return (Folder(Textures) / file).generic_string(); }
    static std::string SEPath(const Path& file) { return (Folder(SE) / file).generic_string(); }

    // スキル・命中音で共有するマウント付き論理パス。省略可否は呼び出し側で扱う。
    static bool ValidSEPath(std::string_view file)
    {
        const auto slash = file.find('/');
        const auto mount = file.substr(0, slash);
        if (slash == file.npos || (mount != Root && mount != Standard && mount != toy::Mount::Assets))
            return false;
        const auto relative = file.substr(slash + 1);
        return relative.substr(0, relative.find('/')) == SE && relative.find('/') != file.npos &&
               !relative.ends_with('/') &&
               relative.find("..") == file.npos && relative.find("//") == file.npos &&
               relative.find("/./") == file.npos && !relative.ends_with("/.") &&
               relative.find_first_of("\\:") == file.npos && relative.find('\0') == file.npos;
    }

    // 定義ファイル名に使える ID。先頭は半角英字、以降は半角英数字と _ のみ。連続する _ は予約済み。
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

    // ToyKit/ は共通素材、定義データ/ は設定を反映した保存先、その他の素材は Assets マウントを基準に解決する。
    Path Resolve(const Path& logical) const
    {
        if (logical.empty() || logical.is_absolute()) return logical;
        if (*logical.begin() == Standard)
        {
            const auto relative = logical.lexically_relative(Standard);
            if (logical == Standard)
            {
                return ProjectPaths::StandardRoot(mAssets);
            }
            if (std::find(relative.begin(), relative.end(), "..") != relative.end())
            {
                return {};
            }
            return ProjectPaths::StandardRoot(mAssets) / relative;
        }
        if (*logical.begin() == toy::Mount::Assets) return mAssets / logical;
        if (*logical.begin() != Root)
        {
            return mAssets / toy::Mount::Assets / logical;
        }
        if (mDefinitions.root.empty()) return {};
        if (logical == Root)
        {
            return mDefinitions.root;
        }
        return mDefinitions.Resolve(logical.lexically_relative(Root));
    }

    // 実ファイルから保存用の論理パスに戻す。割り当ての内側では最も深いフォルダーを優先する。
    Path Logical(const Path& file) const;
    // ファイル選択ダイアログではリンク解決後も Models 配下にあることを確認する。
    Path LogicalModel(const Path& file) const;

    // 定義の出力先は初回保存前（まだディレクトリがない場合）も同じ設定で解決する。
    Path Directory(const char* folder) const { return Resolve(Folder(folder)); }

    // Lua の種類ごとに指定された論理フォルダーから解決する。
    // 設定後に作られたリンクも含め、スクリプトへの経路を毎回確認する。
    Path ScriptFile(const char* folder, const Path& name) const
    {
        const auto& base = mDefinitions.root;
        if (!folder || base.empty() || name.empty() || name.has_root_path() || std::filesystem::is_symlink(base)) return {};
        const auto relative = Directory(folder).lexically_relative(base);
        if (relative.empty()) return {};
        auto file = base;
        for (const auto& component : relative / name)
        {
            if (component == ".." || component == ".") return {};
            file /= component;
            std::error_code ec;
            const auto status = std::filesystem::symlink_status(file, ec);
            if (std::filesystem::is_symlink(status) || (ec && ec != std::errc::no_such_file_or_directory))
                return {};
        }
        return file;
    }

    const Path& GameRoot() const { return mAssets; }
    const Path& DataRoot() const { return mDefinitions.root; }
    bool Enabled() const { return mEnabled; }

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
        if (mAssets.empty() || (folder && mDefinitions.root.empty()))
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
            const auto text = (folder ? Folder(folder) / relative : relative).generic_u8string();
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
        auto result = font ? DefinitionPaths(mAssets / "Assets", {}).Files(nullptr, extensions) : Files(folder, extensions);
        if (!mEnabled || !folder)
        {
            return result;
        }
        const auto standard = Resolve(Standard);
        for (const auto& file : DefinitionPaths(standard / folder, {}).Files(nullptr, extensions))
        {
            result.emplace_back((Path(Standard) / folder / file).generic_string());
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
    static Config Mounted(const AssetManager& assets)
    {
        const auto* mount = assets.FindMount(Root);
        return mount ? *mount : Config{};
    }

    Path mAssets;
    AssetManager::MountPoint mDefinitions;
    bool mEnabled { false };
};

} // namespace toy::kit
