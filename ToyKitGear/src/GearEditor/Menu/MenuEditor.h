#pragma once
#include "KitStudio/MenuDocument.h"

namespace toy::kit::gear {
class MenuEditor
{
public:
    explicit MenuEditor(const DefinitionPaths& paths) : document(paths) {}
    void Open(const std::string& id);
    void Draw();
    bool Dirty() const { return !draft.id.empty() && (document.IsNew() || draft != document.Baseline()); }
private:
    MenuDocument document;
    MenuDesc draft;
    std::string newId, error;
    int selected = 0;
    void Inspector();
    void Load(const std::string& id);
};
} // namespace toy::kit::gear
