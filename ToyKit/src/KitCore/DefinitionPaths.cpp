#include "KitCore/DefinitionPaths.h"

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

std::filesystem::path DefinitionPaths::Logical(const Path& file) const
{
    if (file.empty()) return {};
    Path base, prefix;
    if (Inside(file, DataRoot()))
    {
        base = DataRoot();
        prefix = Root;
        for (auto name : Folders)
        {
            const auto directory = Directory(name);
            if (Inside(directory, base) && Inside(file, directory))
            {
                base = directory;
                prefix = Folder(name);
            }
        }
    }
    else
    {
        for (const auto* mount : {toy::Mount::Assets, Standard})
        {
            const auto directory = Resolve(mount);
            if (!Inside(file, directory)) continue;
            base = directory;
            prefix = mount;
            break;
        }
    }
    if (base.empty()) return {};
    const auto logical = file == base ? prefix : prefix / file.lexically_relative(base);
    return Resolve(logical) == file ? logical : Path{};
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
