#include "GearUI/Text.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "KitStudio/Asset/AssetCatalog.h"
#include "KitCore/Project/ProjectPaths.h"
#include "Library.h"
#include <stdexcept>

namespace studio::assets {
using Paths = toy::kit::DefinitionPaths;

std::string Lower(std::string text)
{
    for (char& c : text)
    {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

static bool Inside(const Path& file, const Path& base)
{
    const auto rel = file.lexically_relative(base);
    return !rel.empty() && std::find(rel.begin(), rel.end(), "..") == rel.end();
}

Library::Library(const Project& selected)
    : AssetOperations(selected.Paths()), project(selected),
      assets(project.Paths().Resolve(toy::Mount::Assets)), kit(project.Paths().Resolve(Paths::Standard)),
      engine(project.game.parent_path().parent_path() / "ToyLib")
{
    if (!project.Paths().Enabled() || fs::is_symlink(root) || fs::is_symlink(project.game))
    {
        throw std::runtime_error(toy::kit::gear::Tr("Select a game with a local KitGear directory."));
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
        for (const auto& entry : toy::kit::assets::AssetCatalog::Scan(dir))
        {
            auto name = Utf8(entry.file.filename());
            entries.push_back({entry.file, entry.kind, name, Lower(name)});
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
    if (logical.empty() && !Inside(file, root))
    {
        throw std::runtime_error(toy::kit::gear::Tr("No logical path for this file."));
    }
    return logical;
}

std::string Library::Designer(const Path& file) const
{
    using namespace toy::kit::assets;
    if (!Inside(file, root))
    {
        return {};
    }
    switch (AssetCatalog::Classify(Logical(file)))
    {
    case DefinitionKind::Flow: return "FlowDesigner";
    case DefinitionKind::Asset: return "AssetDesigner";
    case DefinitionKind::Layout: return Utf8(project.game.filename());
    default: return {};
    }
}
}
