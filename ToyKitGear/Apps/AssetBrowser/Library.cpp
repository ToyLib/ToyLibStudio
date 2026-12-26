#include "../../../Game/ProjectData.h"
#include "AssetDesigner/Document.h"
#include "KitCore/ProjectPaths.h"
#include "Library.h"
#include <stdexcept>

namespace studio::assets {
using Paths = game_entry::ProjectData;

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
    : project{fs::absolute(game).lexically_normal()}, root(project.Paths().DataRoot()),
      assets(project.Paths().Resolve(toy::Mount::Assets)), kit(project.Paths().Resolve(Paths::Standard)),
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
    if (file == engine)
    {
        return "ToyLib";
    }
    if (Inside(file, engine))
    {
        return Path("ToyLib") / file.lexically_relative(engine);
    }
    const auto logical = project.Paths().Logical(file);
    if (logical.empty() && !Inside(file, root)) throw std::runtime_error("No logical path for this file.");
    return logical;
}

std::string Library::Designer(const Path& file) const
{
    if (!Inside(file, root) || Lower(Utf8(file.extension())) != ".json")
    {
        return {};
    }
    auto logical = Logical(file);
    auto folder = logical.parent_path();
    if (logical == Paths::Flow())
    {
        return "FlowDesigner";
    }
    if (!Folder(logical).empty())
    {
        return "AssetDesigner";
    }
    if (Inside(folder, Paths::Folder(Paths::Scenarios)) || (Inside(folder, Paths::Folder(Paths::Scenes)) && logical.filename() == Paths::SceneFilename(Paths::SceneFile::Phases)))
    {
        return "FlowDesigner";
    }
    if (folder.parent_path() == Paths::Folder(Paths::Scenes) && file.filename() == Paths::SceneFilename(Paths::SceneFile::Layout))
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
