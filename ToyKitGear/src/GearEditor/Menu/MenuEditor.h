#pragma once
#include "KitStudio/MenuDocument.h"
#include "MenuPreview.h"

namespace toy::kit::gear {
class MenuEditor
{
public:
    explicit MenuEditor(const DefinitionPaths& paths) : document(paths) {}
    void Open(const std::string& id);
    void Draw();
    void StartTest();
    void Check(std::vector<std::string>& issues) const;
    bool Dirty() const { return !draft.id.empty() && (document.IsNew() || draft != document.Baseline()); }
private:
    MenuDocument document;
    MenuDesc draft;
    std::string newId, error;
    int selected = 0;
    MenuPreview preview;
    bool testing = false;
    void Test();
    void Inspector();
    void Load(const std::string& id);
};
} // namespace toy::kit::gear
