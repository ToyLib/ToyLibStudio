#include "KitCore/ProjectPaths.h"
#include "Library.h"
#include <stdexcept>

namespace studio::assets {
using Paths = toy::kit::GearPaths;

std::string Lower(std::string text)
{
    for (char& c : text)
    {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

static Kind Type(const Path& file)
{
    auto ext = Lower(Utf8(file.extension()));
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".webp")
    {
        return Kind::Image;
    }
    if (ext == ".gltf" || ext == ".glb")
    {
        return Kind::Model;
    }
    if (ext == ".wav" || ext == ".ogg")
    {
        return Kind::Audio;
    }
    if (ext == ".json")
    {
        return Kind::Definition;
    }
    return Kind::Other;
}

static bool Inside(const Path& file, const Path& base)
{
    const auto rel = file.lexically_relative(base);
    return !rel.empty() && std::find(rel.begin(), rel.end(), "..") == rel.end();
}

Library::Library(const Path& game)
    : project{fs::absolute(game).lexically_normal()}, root(project.game / Paths::Root),
      assets(project.game / "Assets"), kit(toy::kit::ProjectPaths::StandardRoot(project.game)),
      engine(project.game.parent_path().parent_path() / "ToyLib")
{
    if (!project.Paths().Enabled() || fs::is_symlink(root) || fs::is_symlink(project.game))
    {
        throw std::runtime_error("Select a game with a local KitGear directory.");
    }
    Refresh();
}

void Library::Refresh()
{
    entries.clear();
    hasAssets = false;
    for (const auto& dir : {root, assets, kit, engine / "Shaders", engine / "Settings"})
    {
        if (!fs::is_directory(dir) || fs::is_symlink(dir))
        {
            continue;
        }
        if (dir == assets)
        {
            hasAssets = true;
        }
        for (const auto& entry : fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied))
        {
            if (entry.is_symlink() || (!entry.is_directory() && !entry.is_regular_file()))
            {
                continue;
            }
            auto name = Utf8(entry.path().filename());
            if (name == ".DS_Store")
            {
                continue;
            }
            entries.push_back({entry.path(), entry.is_directory() ? Kind::Folder : Type(entry.path()), name, Lower(name)});
        }
        if (dir.parent_path() == engine)
        {
            entries.push_back({dir,Kind::Folder,Utf8(dir.filename()),Lower(Utf8(dir.filename()))});
        }
    }
    std::sort(entries.begin(), entries.end(), [](const Item& a, const Item& b) {
        if ((a.kind == Kind::Folder) != (b.kind == Kind::Folder))
        {
            return a.kind == Kind::Folder;
        }
        return a.search < b.search;
    });
}

Path Library::Logical(const Path& file) const
{
    if (Inside(file, assets))
    {
        return file.lexically_relative(project.game);
    }
    if (file == kit)
    {
        return "ToyKit";
    }
    if (file == engine)
    {
        return "ToyLib";
    }
    if (Inside(file, kit))
    {
        return Path("ToyKit") / file.lexically_relative(kit);
    }
    if (Inside(file, engine))
    {
        return Path("ToyLib") / file.lexically_relative(engine);
    }
    if (!Inside(file, root))
    {
        throw std::runtime_error("Outside KitGear.");
    }
    Path best = root, logical = Paths::Root;
    for (auto name : Paths::Folders)
    {
        auto dir = project.Paths().Directory(name);
        if (Inside(file, dir) && Inside(dir, best))
        {
            best = dir;
            logical = Paths::Folder(name);
        }
    }
    return file == best ? logical : logical / file.lexically_relative(best);
}

std::string Library::Designer(const Path& file) const
{
    if (!Inside(file, root) || Lower(Utf8(file.extension())) != ".json")
    {
        return {};
    }
    auto logical = Logical(file);
    auto folder = logical.parent_path();
    if (logical == "KitGear/GameFlow.json")
    {
        return "FlowDesigner";
    }
    if (folder == "KitGear/Characters")
    {
        return "CharacterDesigner";
    }
    if (Inside(folder, "KitGear/Scenarios") || (Inside(folder, "KitGear/Scenes") && logical.filename() == "Phases.json"))
    {
        return "FlowDesigner";
    }
    if (Inside(folder,"KitGear/Terrain") && Utf8(file).ends_with(".terrain.json"))
    {
        return "TerrainDesigner";
    }
    if (Inside(folder,"KitGear/Objects"))
    {
        return "ObjectDesigner";
    }
    if (folder == "KitGear/Projectiles")
    {
        return "ProjectileDesigner";
    }
    if (Inside(folder,"KitGear/Particles"))
    {
        return "ParticleDesigner";
    }
    if (folder.parent_path() == "KitGear/Scenes" && file.filename() == "Layout.json")
    {
        return Utf8(project.game.filename());
    }
    return {};
}

bool Library::Writable(const Path& file) const
{
    if (!Inside(file, root) || file != file.lexically_normal() || fs::is_symlink(project.game))
    {
        return false;
    }
    for (auto p = file; ; p = p.parent_path())
    {
        if (fs::is_symlink(p))
        {
            return false;
        }
        if (p == root)
        {
            return true;
        }
        if (p == p.parent_path())
        {
            return false;
        }
    }
}

Path Library::Destination(const Path& dir, const std::string& name) const
{
    if (!Writable(dir) || !fs::is_directory(dir))
    {
        throw std::runtime_error("Choose a Project folder.");
    }
    if (name.empty() || name.back() == '.' || name.back() == ' ' ||
        name.find_first_of("/\\:*?\"<>|") != std::string::npos ||
        std::any_of(name.begin(), name.end(), [](unsigned char c) { return c < 32; }))
    {
        throw std::runtime_error("Enter a valid file or folder name.");
    }
    auto dest = dir / Path(std::u8string(name.begin(), name.end()));
    if (fs::exists(fs::symlink_status(dest)))
    {
        throw std::runtime_error("Name already exists.");
    }
    return dest;
}

Path Library::Create(const Path& dir, const std::string& name, const Path& source) const
{
    auto dest = Destination(dir, name);
    if (source.empty())
    {
        if (!fs::create_directory(dest))
        {
            throw std::runtime_error("Cannot create directory.");
        }
    }
    else
    {
        if (fs::is_symlink(source) || !fs::is_regular_file(source))
        {
            throw std::runtime_error("Select a regular file.");
        }
        fs::copy_file(source, dest);
    }
    return dest;
}

Path Library::Rename(const Path& file, const std::string& name) const
{
    if (file == root || !Writable(file))
    {
        throw std::runtime_error("Read-only selection.");
    }
    auto dest = Destination(file.parent_path(), name);
    fs::rename(file, dest);
    return dest;
}

void Library::Remove(const Path& file) const
{
    if (file == root || !Writable(file))
    {
        throw std::runtime_error("Read-only selection.");
    }
    if (!fs::remove(file))
    {
        throw std::runtime_error("Item no longer exists.");
    }
}
}
