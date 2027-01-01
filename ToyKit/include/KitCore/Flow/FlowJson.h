#pragma once
#include "KitCore/Project/DefinitionPaths.h"

#include "KitCore/Flow/FlowDocument.h"
#include <filesystem>
#include <optional>

namespace toy::kit {

FlowDocument ParseFlowDocument(const std::string& json);
FlowDocument ReadFlowDocument(const std::filesystem::path& file);
FlowDefinition ParseFlow(const std::string& json);
std::string FlowJson(const FlowDocument& flow);
std::optional<FlowDefinition> LoadFlow(const std::filesystem::path& file);
FlowDefinition ReadFlow(const std::filesystem::path& file);
// 新規作成時は original に nullptr を渡す。更新時は外部変更を検出する。
void SaveFlow(const DefinitionPaths& paths, const FlowDocument& flow, const FlowDocument* original);
}
