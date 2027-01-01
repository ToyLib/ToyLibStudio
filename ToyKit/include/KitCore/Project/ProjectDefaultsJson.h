#pragma once

#include "KitCore/Project/ProjectDefaults.h"
#include <string>

namespace toy::kit {

class DefinitionPaths;

// 省略したセクションには Kit の既定値を使う。不正な入力は例外で通知する。
ProjectDefaults ParseProjectDefaults(const std::string& json);
// 定義ルートまたは Defaults.json がない作品では Kit 標準値を返す。
ProjectDefaults LoadProjectDefaults(const DefinitionPaths& paths);
std::string ProjectDefaultsJson(const ProjectDefaults& defaults = {});

} // namespace toy::kit
