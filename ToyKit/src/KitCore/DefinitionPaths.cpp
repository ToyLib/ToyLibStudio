#include "KitCore/DefinitionPaths.h"
#include <stdexcept>

namespace toy::kit {
namespace {
namespace fs = std::filesystem;

bool Inside(const fs::path& file, const fs::path& base)
{
    if (base.empty()) return false;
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
            config.directories.try_emplace(folder, DefaultDirectory(folder));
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
    if (!ValidBehaviorScriptName(script)) return {};
    const bool registered = script.starts_with(GameBehaviorPrefix);
    if (registered) script.remove_prefix(GameBehaviorPrefix.size());
    return ScriptFile(registered ? GameBehaviorScripts : BehaviorScripts,
                      fs::path(std::u8string(script.begin(), script.end())));
}

void DefinitionPaths::ValidateProjectileScriptName(std::string_view name)
{
    if (!name.ends_with(".lua") || !ValidId(name.substr(0, name.size() - 4)))
        throw std::invalid_argument("Expected a Lua filename such as Orbit.lua");
}

fs::path DefinitionPaths::ProjectileScript(const std::string& name) const
{
    ValidateProjectileScriptName(name);
    const auto path = ScriptFile(ProjectileScripts, name);
    if (path.empty()) throw std::invalid_argument("Invalid projectile script path");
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
    }
    throw std::invalid_argument("Invalid scene file kind");
}

fs::path DefinitionPaths::SceneFileIn(const Path& directory, SceneFile kind)
{
    return directory.empty() ? Path{} : directory / SceneFilename(kind);
}

fs::path DefinitionPaths::SceneDestination(const Path& logical, SceneFile kind) const
{
    if (logical.empty() || DataRoot().empty() || logical.has_root_path()) return {};
    const auto parent = logical.parent_path();
    const auto scene = parent.filename().string();
    if (logical != ScenePath(scene, kind))
    {
        if (kind != SceneFile::Environment ||
            EnvironmentPresetId(parent.parent_path().filename().string(), logical).empty()) return {};
    }
    return CheckedFile(Resolve(logical));
}

bool DefinitionPaths::IsSceneDestination(const Path& file, SceneFile kind) const
{
    if (file.empty()) return false;
    const auto parent = file.parent_path();
    if (file == SceneDestination(ScenePath(parent.filename().string(), kind), kind)) return true;
    if (kind != SceneFile::Environment) return false;
    const auto preset = EnvironmentPreset(parent.parent_path().filename().string(), file.stem().string());
    return file == SceneDestination(preset, kind);
}

fs::path DefinitionPaths::HudDestination(const std::string& id) const
{
    return ValidId(id) ? CheckedFile(Resolve(HUD(id))) : Path{};
}

fs::path DefinitionPaths::CheckedFile(const Path& file) const
{
    auto path = DataRoot();
    if (path.empty() || file.empty()) return {};
    const auto relative = file.lexically_relative(path);
    if (relative.empty()) return {};
    auto valid = [](const Path& entry) {
        std::error_code ec;
        const auto status = fs::symlink_status(entry, ec);
        return !fs::is_symlink(status) && (!ec || ec == std::errc::no_such_file_or_directory);
    };
    if (!valid(path)) return {};
    for (const auto& part : relative)
    {
        if (part == ".." || part == ".") return {};
        path /= part;
        if (!valid(path)) return {};
    }
    return path;
}

fs::path DefinitionPaths::EnvironmentPresets(const std::string& scene)
{
    return ValidId(scene) ? Scene(scene) / "Environments" : Path{};
}

fs::path DefinitionPaths::EnvironmentPreset(const std::string& scene, const std::string& preset)
{
    if (!ValidId(scene) || !ValidId(preset)) return {};
    if (preset == "Default") return ScenePath(scene, SceneFile::Environment);
    return EnvironmentPresets(scene) / JsonFile(preset);
}

std::string DefinitionPaths::EnvironmentPresetId(const std::string& scene, const Path& logical)
{
    if (!ValidId(scene) || logical.empty()) return {};
    if (logical == EnvironmentPreset(scene, "Default")) return "Default";
    const auto id = logical.stem().string();
    return logical == EnvironmentPreset(scene, id) ? id : std::string{};
}

std::string DefinitionPaths::TerrainId(const Path& file)
{
    const auto name = file.filename().string();
    if (!name.ends_with(TerrainSuffix)) return {};
    const auto id = name.substr(0, name.size() - std::string_view(TerrainSuffix).size());
    return ValidId(id) ? id : std::string{};
}

fs::path DefinitionPaths::TerrainHeight(const Path& file)
{
    const auto id = TerrainId(file);
    if (id.empty()) throw std::invalid_argument("Invalid terrain file: " + file.string());
    return file.parent_path() / (id + ".height");
}

std::filesystem::path DefinitionPaths::Logical(const Path& file) const
{
    if (file.empty()) return {};
    Path best, logical;
    for (const auto* name : {Root, toy::Mount::Assets, Standard})
    {
        const auto* mount = mSnapshot->mounts.Find(name);
        if (!mount) continue;
        auto consider = [&](const Path& base, const Path& prefix) {
            if (!Inside(file, base) || (!best.empty() && !Inside(base, best))) return;
            const auto candidate = file == base ? prefix : prefix / file.lexically_relative(base);
            if (Resolve(candidate) != file) return;
            best = base;
            logical = candidate;
        };
        for (const auto& [folder, directory] : mount->directories)
            consider(mount->root / directory, Path(name) / folder);
        if (best.empty() || best != mount->root) consider(mount->root, name);
    }
    return logical;
}

std::filesystem::path DefinitionPaths::LogicalModel(const Path& file) const
{
    const auto model = fs::canonical(file);
    if (!fs::is_regular_file(model)) return {};
    for (const auto* mount : {Root, Standard})
    {
        const auto prefix = Path(mount) / Models;
        const auto directory = Resolve(prefix);
        if (!fs::is_directory(directory)) continue;
        const auto base = fs::canonical(directory);
        if (Inside(model, base)) return prefix / model.lexically_relative(base);
    }
    return {};
}
} // namespace toy::kit
