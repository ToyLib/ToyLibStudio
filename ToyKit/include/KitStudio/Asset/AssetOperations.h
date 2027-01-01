#pragma once
#include "KitCore/Project/DefinitionPaths.h"

namespace toy::kit {
class AssetOperations
{
protected:
    using Path = std::filesystem::path;
private:
    Path game;
    std::vector<Path> directories;
public:
    const Path root;
    explicit AssetOperations(const DefinitionPaths& paths);
    static bool Managed(const Path& file);
    bool CanModify(const Path& file) const;
    bool Writable(const Path& file) const;
    Path Create(const Path& dir, const std::string& name, const Path& source = {}) const;
    Path Rename(const Path& file, const std::string& name) const;
    void Remove(const Path& file) const;
private:
    Path Destination(const Path& dir, const std::string& name) const;
};
}
