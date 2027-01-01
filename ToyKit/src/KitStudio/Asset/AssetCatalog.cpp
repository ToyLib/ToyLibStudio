#include "KitStudio/Asset/AssetCatalog.h"
#include <cctype>

namespace toy::kit::assets {
namespace fs = std::filesystem;
using Path = fs::path;
static Kind Type(const Path& file)
{
    auto ext = file.extension().string();
    for (auto& c : ext)
    {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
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

std::vector<AssetCatalog::Entry> AssetCatalog::Scan(const Path& directory)
{
    std::vector<Entry> entries;
    if (fs::is_symlink(directory) || !fs::is_directory(directory))
    {
        return entries;
    }
    for (const auto& entry : fs::recursive_directory_iterator(directory, fs::directory_options::skip_permission_denied))
    {
        if (entry.is_symlink() || entry.path().filename() == ".DS_Store")
        {
            continue;
        }
        if (entry.is_directory())
        {
            entries.push_back({entry.path(), Kind::Folder});
        }
        else if (entry.is_regular_file())
        {
            entries.push_back({entry.path(), Type(entry.path())});
        }
    }
    return entries;
}

DefinitionKind AssetCatalog::Classify(const Path& logical)
{
    using D = DefinitionPaths;
    if (logical != logical.lexically_normal() || Type(logical) != Kind::Definition)
    {
        return DefinitionKind::Other;
    }
    const auto folder = logical.parent_path();
    const auto within = [&](const char* name) {
        const auto rel = folder.lexically_relative(D::Folder(name));
        return !rel.empty() && *rel.begin() != "..";
    };
    if (logical == D::Flow() || within(D::Scenarios) ||
        (within(D::Scenes) && logical.filename() == D::SceneFilename(D::SceneFile::Phases)))
    {
        return DefinitionKind::Flow;
    }
    if (!Folder(logical).empty())
    {
        return DefinitionKind::Asset;
    }
    if (folder.parent_path() == D::Folder(D::Scenes) && logical.filename() == D::SceneFilename(D::SceneFile::Layout))
    {
        return DefinitionKind::Layout;
    }
    return DefinitionKind::Other;
}
}
