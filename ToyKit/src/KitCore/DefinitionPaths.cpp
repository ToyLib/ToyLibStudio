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
    Path best, logical;
    for (const auto* name : {Root, toy::Mount::Assets, Standard})
    {
        const auto* mount = mMounts.Find(name);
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
