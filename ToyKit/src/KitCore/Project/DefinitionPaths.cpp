#include "KitCore/Project/DefinitionPaths.h"
#include <stdexcept>

namespace toy::kit {
namespace {
namespace fs = std::filesystem;

bool Inside(const fs::path& file, const fs::path& base)
{
    if (base.empty())
    {
        return false;
    }
    const auto relative = file.lexically_relative(base);
    return !relative.empty() && std::find(relative.begin(), relative.end(), "..") == relative.end();
}
}

DefinitionPaths::Snapshot::Snapshot(Path base, AssetMountTable table)
    : game(std::move(base)), mounts(std::move(table))
{
    const auto* data = mounts.Find(Root);
    std::error_code ec;
    enabled = data && !data->root.empty() && fs::is_directory(data->root, ec);
}

DefinitionPaths::DefinitionPaths(const Path& game, Config config)
{
    auto mounts = ProjectPaths::CreateMounts(game);
    if (!config.root.empty())
    {
        for (auto folder : {BehaviorScripts, GameBehaviorScripts, ProjectileScripts})
        {
            config.directories.try_emplace(folder, DefaultDirectory(folder));
        }
        mounts.Mount(Root, config.root, std::move(config.directories));
    }
    mSnapshot = std::make_shared<const Snapshot>(game, std::move(mounts));
}

DefinitionPaths::DefinitionPaths(const AssetManager& assets)
    : mSnapshot(std::make_shared<const Snapshot>(ProjectPaths::Base(assets), assets.Mounts()))
{
}

bool DefinitionPaths::ValidBehaviorScriptName(std::string_view script)
{
    if (script.starts_with(GameBehaviorPrefix))
    {
        script.remove_prefix(GameBehaviorPrefix.size());
    }
    return script.ends_with(".lua") && script.front() != '.' &&
           script.find_first_of("/\\:") == std::string::npos && script.find('\0') == std::string::npos;
}

fs::path DefinitionPaths::BehaviorScript(std::string_view script) const
{
    if (!ValidBehaviorScriptName(script))
    {
        return {};
    }
    const bool registered = script.starts_with(GameBehaviorPrefix);
    if (registered)
    {
        script.remove_prefix(GameBehaviorPrefix.size());
    }
    return ScriptFile(registered ? GameBehaviorScripts : BehaviorScripts,
                      fs::path(std::u8string(script.begin(), script.end())));
}

void DefinitionPaths::ValidateProjectileScriptName(std::string_view name)
{
    if (!name.ends_with(".lua") || !ValidId(name.substr(0, name.size() - 4)))
    {
        throw std::invalid_argument("Expected a Lua filename such as Orbit.lua");
    }
}

fs::path DefinitionPaths::ProjectileScript(const std::string& name) const
{
    ValidateProjectileScriptName(name);
    const auto path = ScriptFile(ProjectileScripts, name);
    if (path.empty())
    {
        throw std::invalid_argument("Invalid projectile script path");
    }
    return path;
}

const char* DefinitionPaths::SceneFilename(SceneFile kind)
{
    switch (kind)
    {
    case SceneFile::Layout: return "Layout.json";
    case SceneFile::Environment: return "Environment.json";
    case SceneFile::Audio: return "Audio.json";
    case SceneFile::Phases: return "Phases.json";
    case SceneFile::HudAssignment: return "HUD.json";
    case SceneFile::Direction: return "Direction.json";
    }
    throw std::invalid_argument("Invalid scene file kind");
}

fs::path DefinitionPaths::SceneFileIn(const Path& directory, SceneFile kind)
{
    return directory.empty() ? Path{} : directory / SceneFilename(kind);
}

fs::path DefinitionPaths::SceneDestination(const Path& logical, SceneFile kind) const
{
    if (logical.empty() || DataRoot().empty() || logical.has_root_path())
    {
        return {};
    }
    const auto parent = logical.parent_path();
    const auto scene = parent.filename().string();
    if (logical != ScenePath(scene, kind))
    {
        if (kind != SceneFile::Environment ||
            EnvironmentPresetId(parent.parent_path().filename().string(), logical).empty())
        {
            return {};
        }
    }
    return CheckedFile(Resolve(logical));
}

bool DefinitionPaths::IsSceneDestination(const Path& file, SceneFile kind) const
{
    if (file.empty())
    {
        return false;
    }
    const auto parent = file.parent_path();
    if (file == SceneDestination(ScenePath(parent.filename().string(), kind), kind))
    {
        return true;
    }
    if (kind != SceneFile::Environment)
    {
        return false;
    }
    const auto preset = EnvironmentPreset(parent.parent_path().filename().string(), file.stem().string());
    return file == SceneDestination(preset, kind);
}

fs::path DefinitionPaths::HudDestination(const std::string& id) const
{
    return ValidId(id) ? CheckedFile(Resolve(HUD(id))) : Path{};
}

namespace {
bool SafeTarget(const fs::path& root, const fs::path& target, fs::file_type type)
{
    if (root.empty() || !target.has_filename())
    {
        return false;
    }
    const auto relative = target.lexically_relative(root);
    if (relative.empty())
    {
        return false;
    }
    auto valid = [](const fs::path& path, fs::file_type expected) {
        std::error_code ec;
        const auto status = fs::symlink_status(path, ec);
        return status.type() == fs::file_type::not_found || (!ec && status.type() == expected);
    };
    auto path = root;
    if (!valid(path, fs::file_type::directory))
    {
        return false;
    }
    for (const auto& part : relative)
    {
        const auto name = part.string();
        if (part == ".." || part == "." || name.find_first_of("\\:") != std::string::npos ||
            name.find('\0') != std::string::npos)
        {
            return false;
        }
        path /= part;
        if (!valid(path, path == target ? type : fs::file_type::directory))
        {
            return false;
        }
    }
    return path == target;
}
}

bool DefinitionPaths::IsDirectoryPath(const Path& root, const Path& directory)
{
    return SafeTarget(root, directory, fs::file_type::directory);
}

bool DefinitionPaths::IsFilePath(const Path& root, const Path& file)
{
    return SafeTarget(root, file, fs::file_type::regular);
}

fs::path DefinitionPaths::CheckedFile(const Path& file) const
{
    return IsFilePath(DataRoot(), file) ? file : Path{};
}

fs::path DefinitionPaths::SourceDirectory(const char* folder) const
{
    const auto dir = Directory(folder);
    if (dir.empty() || IsDirectoryPath(DataRoot(), dir))
    {
        return dir;
    }
    throw std::runtime_error("Invalid definition directory: " + dir.string());
}

fs::path DefinitionPaths::Source(const Path& logical) const
{
    if (logical.empty())
    {
        return {};
    }
    if (*logical.begin() == Standard)
    {
        const auto file = Resolve(logical);
        if (file.empty() || IsFilePath(Resolve(Standard), file))
        {
            return file;
        }
        throw std::runtime_error("Invalid standard source: " + logical.string());
    }
    if (*logical.begin() != Root)
    {
        throw std::runtime_error("Expected a definition path: " + logical.string());
    }
    if (DataRoot().empty())
    {
        return {};
    }
    return RequireDefinitionFile(logical);
}

fs::path DefinitionPaths::JsonSource(const char* folder, const Path& logical) const
{
    if (!Inside(logical, Folder(folder)))
    {
        throw std::runtime_error("Invalid JSON source: " + logical.string());
    }
    const auto file = Resolve(logical);
    RequireJsonFile(folder, file, logical.stem().string());
    return file;
}

fs::path DefinitionPaths::RequireDefinitionFile(const Path& logical) const
{
    if (logical.empty() || *logical.begin() != Root)
    {
        throw std::runtime_error("Expected a definition path: " + logical.string());
    }
    const auto resolved = Resolve(logical);
    // ビルド用カタログだけは入力側とは別の出力ルートにマウントできる。
    if (logical == CharacterAPI() || logical == BehaviorAPI())
    {
        const auto generated = Directory(Generated);
        if (resolved == generated / logical.filename() && IsFilePath(generated.parent_path(), resolved))
        {
            return resolved;
        }
        throw std::runtime_error("Invalid generated file: " + logical.string());
    }
    const auto file = CheckedFile(resolved);
    if (file.empty())
    {
        throw std::runtime_error("Invalid definition file: " + logical.string());
    }
    return file;
}

void DefinitionPaths::RequireJsonFile(const char* folder, const Path& file, const std::string& id) const
{
    const auto base = Directory(folder);
    const std::string_view kind(folder);
    const bool flat = kind == Captures || kind == Projectiles || kind == Items || kind == Menus;
    // 台本は eventID とファイル名が独立している。その他の定義では ID と一致させる。
    if (!Inside(file, base) || file.extension() != ".json" || (flat && file.parent_path() != base) ||
        (kind != Scenarios && (!ValidId(id) || file.filename() != JsonFile(id))) || CheckedFile(file).empty())
    {
        throw std::runtime_error("Invalid definition file: " + file.string());
    }
}

void DefinitionPaths::RequireTerrainFile(const Path& file, bool mesh) const
{
    const auto id = mesh ? file.stem().string() : TerrainId(file);
    if (!ValidId(id) || file != RequireDefinitionFile(mesh ? TerrainMesh(id) : TerrainFile(id)) ||
        (!mesh && CheckedFile(TerrainHeight(file)).empty()))
    {
        throw std::runtime_error("Invalid terrain file: " + file.string());
    }
}

fs::path DefinitionPaths::EnvironmentPresets(const std::string& scene)
{
    return ValidId(scene) ? Scene(scene) / "Environments" : Path{};
}

fs::path DefinitionPaths::EnvironmentPreset(const std::string& scene, const std::string& preset)
{
    if (!ValidId(scene) || !ValidId(preset))
    {
        return {};
    }
    if (preset == "Default")
    {
        return ScenePath(scene, SceneFile::Environment);
    }
    return EnvironmentPresets(scene) / JsonFile(preset);
}

std::string DefinitionPaths::EnvironmentPresetId(const std::string& scene, const Path& logical)
{
    if (!ValidId(scene) || logical.empty())
    {
        return {};
    }
    if (logical == EnvironmentPreset(scene, "Default"))
    {
        return "Default";
    }
    const auto id = logical.stem().string();
    return logical == EnvironmentPreset(scene, id) ? id : std::string{};
}

std::string DefinitionPaths::TerrainId(const Path& file)
{
    const auto name = file.filename().string();
    if (!name.ends_with(TerrainSuffix))
    {
        return {};
    }
    const auto id = name.substr(0, name.size() - std::string_view(TerrainSuffix).size());
    return ValidId(id) ? id : std::string{};
}

fs::path DefinitionPaths::TerrainHeight(const Path& file)
{
    const auto id = TerrainId(file);
    if (id.empty())
    {
        throw std::invalid_argument("Invalid terrain file: " + file.string());
    }
    return file.parent_path() / (id + ".height");
}

std::filesystem::path DefinitionPaths::Logical(const Path& file) const
{
    if (file.empty())
    {
        return {};
    }
    Path best, logical;
    for (const auto* name : {Root, toy::Mount::Assets, Standard})
    {
        const auto* mount = mSnapshot->mounts.Find(name);
        if (!mount)
        {
            continue;
        }
        auto consider = [&](const Path& base, const Path& prefix) {
            if (!Inside(file, base) || (!best.empty() && !Inside(base, best)))
            {
                return;
            }
            const auto candidate = file == base ? prefix : prefix / file.lexically_relative(base);
            if (Resolve(candidate) != file)
            {
                return;
            }
            best = base;
            logical = candidate;
        };
        for (const auto& [folder, directory] : mount->directories)
        {
            consider(mount->root / directory, Path(name) / folder);
        }
        if (best.empty() || best != mount->root)
        {
            consider(mount->root, name);
        }
    }
    return logical;
}

std::filesystem::path DefinitionPaths::LogicalModel(const Path& file) const
{
    const auto model = fs::canonical(file);
    if (!fs::is_regular_file(model))
    {
        return {};
    }
    for (const auto* mount : {Root, Standard})
    {
        const auto prefix = Path(mount) / Models;
        const auto directory = Resolve(prefix);
        if (!fs::is_directory(directory))
        {
            continue;
        }
        const auto base = fs::canonical(directory);
        if (Inside(model, base))
        {
            return prefix / model.lexically_relative(base);
        }
    }
    return {};
}
} // namespace toy::kit
