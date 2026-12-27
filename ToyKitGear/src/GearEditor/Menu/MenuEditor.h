#pragma once
#include <functional>
#include "KitStudio/MenuDocument.h"
#include "MenuPreview.h"

namespace toy::kit::gear {
class MenuEditor
{
public:
    explicit MenuEditor(const DefinitionPaths& paths) : document(paths) {}
    void Open(const std::string& id);
    void Draw(const std::vector<std::string>& providers = {}, std::function<bool()> reload = {});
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
    std::vector<MenuItemDesc> staticRows;
    void Inspector(const std::vector<std::string>& providers);
    void Sample(const MenuDesc& page);
    void Load(const std::string& id);
};
} // namespace toy::kit::gear
