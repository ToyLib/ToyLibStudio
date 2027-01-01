#pragma once
#include "KitCore/Project/DefinitionPaths.h"
#include "KitUI/Menu/MenuDesc.h"
#include <map>

namespace toy::kit {
MenuDesc ParseMenu(const std::string& source);
std::string MenuJson(const MenuDesc& menu);
MenuDesc ReadMenu(const DefinitionPaths& paths, const std::string& id);
std::vector<std::string> MenuIds(const DefinitionPaths& paths);
using MenuTree = std::map<std::string, MenuDesc>;
class EventRegistry;
void ValidateMenuTree(const MenuTree& tree, const EventRegistry& events, const std::vector<std::string>* providers = nullptr);
// 編集中のルートも含め、参照切れと循環を検査する。
MenuTree ResolveMenus(const DefinitionPaths& paths, const MenuDesc& root);
} // namespace toy::kit
