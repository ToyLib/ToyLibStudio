#pragma once

#include "KitCore/Project/ProjectPaths.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <initializer_list>
#include <memory>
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
    static constexpr const char* Standard{toy::Mount::ToyKit};
    static constexpr const char* Root{toy::Mount::Definitions};
    static constexpr const char* Characters{"Characters"};
    static constexpr const char* Font{"Font"};
    static constexpr const char* Models{"Models"};
    static constexpr const char* Terrain{"Terrain"};
    static constexpr const char* Projectiles{"Projectiles"};
    static constexpr const char* Particles{"Particles"};
    static constexpr const char* Captures{"Captures"};
    static constexpr const char* Objects{"Objects"};
    static constexpr const char* Textures{"Textures"};
    static constexpr const char* BGM{"BGM"};
    static constexpr const char* SE{"SE"};
    static constexpr const char* Scenes{"Scenes"};

    static constexpr const char* Items{"Items"};
    static constexpr const char* Menus{"Menus"};
    static constexpr const char* HUDs{"HUDs"};
    static constexpr const char* Scenarios{"Scenarios"};

    static constexpr const char* StateGraphs{"StateGraphs"};
    static constexpr const char* BehaviorOverrides{"BehaviorOverrides"};
    static constexpr const char* BehaviorScripts{"BehaviorScripts"};
    static constexpr const char* GameBehaviorScripts{"GameBehaviorScripts"};
    static constexpr const char* ProjectileScripts{"ProjectileScripts"};

    static constexpr const char* DefaultDirectory(const char* folder)
    {
        if (std::string_view(folder) == BehaviorScripts)
        {
            return "Scripts/Behaviors";
        }
        if (std::string_view(folder) == GameBehaviorScripts)
        {
            return "Scripts/GameBehaviors";
        }
        if (std::string_view(folder) == ProjectileScripts)
        {
            return "Scripts/Projectiles";
        }
        return folder;
    }

    static constexpr const char* Folders[]{
        Characters, Models, Terrain, Particles, Objects, Captures, Textures, BGM, SE, Scenes, HUDs, Menus, Items, Scenarios,
        StateGraphs, BehaviorOverrides, BehaviorScripts, GameBehaviorScripts, Projectiles, ProjectileScripts
    };

    // 物理ルートと論理フォルダーの割り当ては作品側が決める。
    using Config = AssetManager::MountPoint;
    DefinitionPaths(const Path& game, Config config);
    // コピーは同じ不変のマウント設定を共有する。再取得は次のシーン初期化時に行う。
    explicit DefinitionPaths(const AssetManager& assets);
    void Mount(AssetManager& assets) const { ProjectPaths::Apply(assets, mSnapshot->mounts); }

    enum class SceneFile { Layout, Environment, Audio, Phases, HudAssignment, Direction };
    static const char* SceneFilename(SceneFile kind);
    static Path Scene(const std::string& id) { return ValidId(id) ? Folder(Scenes) / id : Path{}; }
    // 列挙済みの物理ディレクトリと論理パスでファイル名の規則を共有する。
    static Path SceneFileIn(const Path& directory, SceneFile kind);
    static Path ScenePath(const std::string& id, SceneFile kind) { return SceneFileIn(Scene(id), kind); }
    // 保存のたびに対象の種類と論理パスを検証し、定義ルートからのリンクを拒否する。
    Path SceneDestination(const Path& logical, SceneFile kind) const;
    bool IsSceneDestination(const Path& file, SceneFile kind) const;
    static bool IsDirectoryPath(const Path& root, const Path& directory);
    static bool IsFilePath(const Path& root, const Path& file);
    // 未配置は各 JSON API が扱う。ルート外・リンク・種別違いはファイルを開く前に拒否する。
    Path Source(const Path& logical) const;
    Path JsonSource(const char* folder, const Path& logical) const;
    Path SourceDirectory(const char* folder) const;
    Path RequireDefinitionFile(const Path& logical) const;
    void RequireJsonFile(const char* folder, const Path& file, const std::string& id = {}) const;
    void RequireTerrainFile(const Path& file, bool mesh = false) const;
    Path HudDestination(const std::string& id) const;
    static Path EnvironmentPresets(const std::string& scene);
    static Path EnvironmentPreset(const std::string& scene, const std::string& preset);
    static std::string EnvironmentPresetId(const std::string& scene, const Path& logical);

    static Path Defaults() { return Folder("Defaults.json"); }
    static Path Flow() { return Folder("GameFlow.json"); }
    static Path Events() { return Folder("Events.json"); }
    static Path Difficulty() { return Folder("Difficulty.json"); }
    static constexpr const char* Generated{"Generated"};
    static Path CharacterAPI() { return Folder(Generated) / "CharacterAPI.json"; }
    static Path BehaviorAPI() { return Folder(Generated) / "BehaviorAPI.lua"; }
    static Path JsonFile(const std::string& id) { return id + ".json"; }
    static Path Graph(const std::string& id) { return Folder(StateGraphs) / JsonFile(id); }
    static Path Override(const std::string& id) { return Folder(BehaviorOverrides) / JsonFile(id); }
    static Path Capture(const std::string& id) { return Folder(Captures) / JsonFile(id); }
    static Path StandardTemplates(const char* folder) { return Path(Standard) / "Templates" / folder; }
    static Path StandardCapture(const std::string& id) { return StandardTemplates(Captures) / JsonFile(id); }
    static Path StandardUtilities() { return Path(Standard) / "Scripts/Utilities"; }
    static Path StandardLuaTemplates() { return Path(Standard) / "Scripts/Templates"; }
    static std::string LuaFile(const std::string& id) { return id + ".lua"; }
    static Path BehaviorDeclaration(Path script) { return script.replace_extension(".json"); }
    static Path StandardBehaviors() { return Path(Standard) / "Behaviors"; }

    // 定義データを明示して参照する場合のマウント相対パス。
    // 定義データのないゲームにも対応する探索には Relative / Directory を使う。
    static Path Folder(const char* name) { return Path(Root) / name; }
    static std::string Prefix(const char* name) { return Folder(name).generic_string() + "/"; }
    static constexpr const char* TerrainSuffix{".terrain.json"};
    static Path TerrainFile(const std::string& id) { return Folder(Terrain) / (id + TerrainSuffix); }
    static Path TerrainMesh(const std::string& id) { return Folder(Terrain) / (id + ".glb"); }
    static std::string TerrainTexturePrefix(const char* mount)
    {
        return (Path(mount) / Terrain / Textures).generic_string() + "/";
    }
    static std::string TerrainId(const Path& file);
    static bool ValidTerrainPath(const Path& logical)
    {
        const auto id = TerrainId(logical);
        return !id.empty() && logical == TerrainFile(id);
    }
    static Path TerrainHeight(const Path& file);
    static Path Character(const std::string& id) { return Folder(Characters) / JsonFile(id); }
    static Path Projectile(const std::string& id) { return Folder(Projectiles) / JsonFile(id); }
    static Path HUD(const std::string& id) { return Folder(HUDs) / JsonFile(id); }
    static std::string Model(const Path& file) { return (Folder(Models) / file).generic_string(); }
    static std::string Texture(const Path& file) { return (Folder(Textures) / file).generic_string(); }
    static std::string SEPath(const Path& file) { return (Folder(SE) / file).generic_string(); }

    // スキル・命中音で共有するマウント付き論理パス。省略可否は呼び出し側で扱う。
    static bool ValidSEPath(std::string_view file)
    {
        const auto slash = file.find('/');
        const auto mount = file.substr(0, slash);
        if (slash == file.npos || (mount != Root && mount != Standard && mount != toy::Mount::Assets))
        {
            return false;
        }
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
    Path Resolve(const Path& logical) const { return mSnapshot->mounts.ResolveLogicalPath(logical); }

    static std::string StandardAsset(const Path& file) { return (Path(Standard) / file).generic_string(); }
    static bool IsSharedAsset(std::string_view file)
    {
        const auto slash = file.find('/');
        const auto mount = file.substr(0, slash);
        return slash != file.npos && (mount == Root || mount == Standard);
    }

    // 実ファイルから保存用の論理パスに戻す。割り当ての内側では最も深いフォルダーを優先する。
    Path Logical(const Path& file) const;
    // ファイル選択ダイアログではリンク解決後も Models 配下にあることを確認する。
    Path LogicalModel(const Path& file) const;

    // 定義の出力先は初回保存前（まだディレクトリがない場合）も同じ設定で解決する。
    Path Directory(const char* folder) const { return Resolve(Folder(folder)); }

    inline static const std::string GameBehaviorPrefix{std::string(GameBehaviorScripts) + "/"};
    static bool ValidBehaviorScriptName(std::string_view script);
    static void ValidateProjectileScriptName(std::string_view name);
    // ゲーム登録分と編集可能な宣言は別の論理フォルダーに解決する。
    Path BehaviorScript(std::string_view script) const;
    Path ProjectileScript(const std::string& name) const;

    const Path& GameRoot() const { return mSnapshot->game; }
    const Path& DataRoot() const
    {
        static const Path empty;
        const auto* mount = mSnapshot->mounts.Find(Root);
        return mount ? mount->root : empty;
    }
    bool Enabled() const { return mSnapshot->enabled; }

    // ゲーム選択時だけ作成する。参照するだけの実行環境では書き込まない。
    bool EnsureDirectories(std::error_code& ec) const
    {
        if (!mSnapshot->enabled)
        {
            ec = std::make_error_code(std::errc::no_such_file_or_directory);
            return false;
        }
        for (auto name : Folders)
        {
            const auto directory = Directory(name);
            if (!IsDirectoryPath(DataRoot(), directory))
            {
                ec = std::make_error_code(std::errc::invalid_argument);
                return false;
            }
            std::filesystem::create_directories(directory, ec);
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
        const auto prefix = folder ? Folder(folder) : Path(toy::Mount::Assets);
        return Enumerate(prefix, extensions, !folder);
    }

private:
    std::vector<std::string> Enumerate(const Path& prefix, std::initializer_list<std::string_view> extensions,
                                       bool relativeNames = false) const
    {
        namespace fs = std::filesystem;
        std::vector<std::string> result;
        const auto dir = Resolve(prefix);
        if (dir.empty())
        {
            return result;
        }
        std::error_code ec;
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
            const auto text = (relativeNames ? relative : prefix / relative).generic_u8string();
            result.emplace_back(reinterpret_cast<const char*>(text.data()), text.size());
        }
        std::sort(result.begin(), result.end());
        return result;
    }

public:
    // 定義ファイルの探索と分け、素材選択時だけ標準セットも列挙する。
    std::vector<std::string> AssetFiles(const char* folder, std::initializer_list<std::string_view> extensions) const
    {
        // ゲーム独自のフォントは従来どおり Assets 以下を探索する。
        const bool font = folder && std::string_view(folder) == Font;
        auto result = font ? Files(nullptr, extensions) : Files(folder, extensions);
        if (!mSnapshot->enabled || !folder)
        {
            return result;
        }
        const auto common = Enumerate(Path(Standard) / folder, extensions);
        result.insert(result.end(), common.begin(), common.end());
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
    // Lua の種類ごとに指定された論理フォルダーから解決する。
    // 設定後に作られたリンクも含め、スクリプトへの経路を毎回確認する。
    Path ScriptFile(const char* folder, const Path& name) const
    {
        if (!folder || name.empty() || name.has_root_path())
        {
            return {};
        }
        return CheckedFile(Directory(folder) / name);
    }

    Path CheckedFile(const Path& file) const;

    struct Snapshot
    {
        Snapshot(Path base, AssetMountTable table);
        Path game;
        AssetMountTable mounts;
        bool enabled;
    };
    std::shared_ptr<const Snapshot> mSnapshot;
};

} // namespace toy::kit
