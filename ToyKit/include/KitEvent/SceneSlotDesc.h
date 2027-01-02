#pragma once

#include "KitEvent/EventRegistry.h"

namespace toy::kit {

enum class SourceKind { All, Self, Definition, Placement };

struct SlotSource
{
    SourceKind kind{SourceKind::All};
    std::string id;
    bool operator==(const SlotSource&) const = default;
};

struct SceneSlotDesc
{
    EventFilter when;
    SlotSource source;
    bool operator==(const SceneSlotDesc&) const = default;
    void Validate(const EventRegistry* registry = nullptr) const;
    bool Accepts(const EventSource& source, std::uint64_t owner) const;
};

void ValidateSceneSlots(const std::vector<SceneSlotDesc>& slots, const EventRegistry* registry = nullptr);

} // namespace toy::kit
