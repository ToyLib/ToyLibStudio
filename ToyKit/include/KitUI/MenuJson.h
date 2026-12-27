#pragma once
#include "KitCore/DefinitionPaths.h"
#include "KitUI/MenuDesc.h"
#include <map>

namespace toy::kit {
MenuDesc ParseMenu(const std::string& source);
std::string MenuJson(const MenuDesc& menu);
MenuDesc ReadMenu(const DefinitionPaths& paths, const std::string& id);
std::vector<std::string> MenuIds(const DefinitionPaths& paths);
using MenuTree = std::map<std::string, MenuDesc>;
// 編集中のルートも含め、参照切れと循環を検査する。
MenuTree ResolveMenus(const DefinitionPaths& paths, const MenuDesc& root);
} // namespace toy::kit
