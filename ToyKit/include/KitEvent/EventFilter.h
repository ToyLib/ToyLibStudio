#pragma once
#include "KitEvent/EventDesc.h"

namespace toy::kit {
class EventRegistry;

struct EventFilter
{
    std::string event;
    EventPayload filter;
    int count{1};
    bool operator==(const EventFilter&) const = default;
    void Validate(const EventRegistry* registry = nullptr) const;
    bool Matches(const Event& value) const;
    bool Advance(const Event& value, int& hits) const;
};
}
