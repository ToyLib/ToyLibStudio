#include "KitEvent/EventFilter.h"
#include <stdexcept>

namespace toy::kit {
void EventFilter::Validate(const EventRegistry* registry) const
{
    if (count < 1 || !EventDesc::ValidName(event))
        throw std::invalid_argument("Invalid event or count: " + event);
    if (registry) registry->Get(event).ValidateConditions(filter);
    else
    {
        // 保存時も標準定義を検証する。ゲーム固有の定義は開始時に照合する。
        static const EventRegistry standard;
        if (const auto* desc = standard.Find(event)) desc->ValidateConditions(filter);
    }
}

bool EventFilter::Matches(const Event& value) const
{
    if (event != value.name) return false;
    for (const auto& [key, expected] : filter)
    {
        auto it = value.payload.find(key);
        if (it == value.payload.end() || it->second != expected) return false;
    }
    return true;
}

bool EventFilter::Advance(const Event& value, int& hits) const
{
    if (!Matches(value) || ++hits < count) return false;
    hits = 0;
    return true;
}
}
