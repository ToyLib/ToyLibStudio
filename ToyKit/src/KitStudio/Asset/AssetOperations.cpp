#include "KitStudio/Asset/AssetOperations.h"
#include <algorithm>
#include <cctype>

namespace toy::kit {
namespace fs = std::filesystem;
using Path = fs::path;
static bool Inside(const Path& file, const Path& base)
{
    const auto rel = file.lexically_relative(base);
    return !rel.empty() && std::find(rel.begin(), rel.end(), "..") == rel.end();
}

AssetOperations::AssetOperations(const DefinitionPaths& paths) : game(paths.GameRoot()), root(paths.DataRoot())
{
    for (auto folder : DefinitionPaths::Folders)
    {
        directories.push_back(paths.Directory(folder));
    }
}

bool AssetOperations::Managed(const Path& file)
{
    auto ext = file.extension().string();
    for (char& c : ext)
    {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return file.filename().string().starts_with('.') || ext == ".json" || ext == ".lua";
}

bool AssetOperations::CanModify(const Path& file) const
{
    if (file == root || !Writable(file) || Managed(file))
    {
        return false;
    }
    if (fs::is_directory(file))
    {
        return std::ranges::find(directories, file) == directories.end() && fs::is_empty(file);
    }
    return fs::is_regular_file(file);
}

bool AssetOperations::Writable(const Path& file) const
{
    if (!Inside(file, root) || file != file.lexically_normal() || fs::is_symlink(game))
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

Path AssetOperations::Destination(const Path& dir, const std::string& name) const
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
    if (Managed(dest))
    {
        throw std::runtime_error("Read-only selection.");
    }
    if (fs::exists(fs::symlink_status(dest)))
    {
        throw std::runtime_error("Name already exists.");
    }
    return dest;
}

Path AssetOperations::Create(const Path& dir, const std::string& name, const Path& source) const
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
        if (Managed(source) || fs::is_symlink(source) || !fs::is_regular_file(source))
        {
            throw std::runtime_error("Select a regular file.");
        }
        fs::copy_file(source, dest);
    }
    return dest;
}

Path AssetOperations::Rename(const Path& file, const std::string& name) const
{
    if (!CanModify(file))
    {
        throw std::runtime_error("Read-only selection.");
    }
    auto dest = Destination(file.parent_path(), name);
    fs::rename(file, dest);
    return dest;
}

void AssetOperations::Remove(const Path& file) const
{
    if (!CanModify(file))
    {
        throw std::runtime_error("Read-only selection.");
    }
    if (!fs::remove(file))
    {
        throw std::runtime_error("Item no longer exists.");
    }
}
}
