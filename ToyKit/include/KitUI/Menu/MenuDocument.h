#pragma once
#include "KitUI/Menu/MenuJson.h"

namespace toy::kit {
class MenuDocument
{
public:
    explicit MenuDocument(DefinitionPaths paths) : paths(std::move(paths)) {}
    void Open(const std::string& id);
    void Create(const std::string& id);
    void Save(const MenuDesc& draft);
    void Delete();
    bool ChangedOnDisk() const;
    bool IsNew() const { return source.empty(); }
    const MenuDesc& Baseline() const { return baseline; }
    const DefinitionPaths& Paths() const { return paths; }
    std::vector<std::string> EventNames() const;
    MenuTree Preview(const MenuDesc& draft) const;
private:
    DefinitionPaths paths;
    MenuDesc baseline;
    std::string source;
};
} // namespace toy::kit
