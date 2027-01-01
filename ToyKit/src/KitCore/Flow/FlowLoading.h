#pragma once

#include "KitCore/Flow/FlowDocument.h"
#include <filesystem>
#include <optional>

namespace toy::kit::detail {
// 起動時は登録済みイベントも構造と同時に検証する。
FlowDefinition BuildFlow(const FlowDocument& document, const EventRegistry* registry);
std::optional<FlowDefinition> LoadFlowFile(const std::filesystem::path& file, const EventRegistry* registry);
}
