#pragma once

#include "KitEvent/EventFilter.h"

namespace toy::kit {

// 空の sourceId は全発行元。selfOnly は定義 ID ではなく購読個体の ID で照合する。
struct SceneSlotDesc
{
    EventFilter when;
    std::string sourceId;
    bool selfOnly = false;
    bool operator==(const SceneSlotDesc&) const = default;
    void Validate(const EventRegistry* registry = nullptr) const;
    bool Accepts(const EventSource& source, std::uint64_t owner) const;
};

void ValidateSceneSlots(const std::vector<SceneSlotDesc>& slots, const EventRegistry* registry = nullptr);

} // namespace toy::kit
