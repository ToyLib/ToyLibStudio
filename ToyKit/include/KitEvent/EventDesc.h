#pragma once
#include "KitEvent/Event.h"
#include <vector>
#include <string_view>

namespace toy::kit {

enum class EventFieldType { Boolean, Integer, Number, String };

struct EventFieldDesc
{
    std::string name;
    EventFieldType type = EventFieldType::String;
    bool operator==(const EventFieldDesc&) const = default;
    bool required = true;
    std::vector<std::string> choices; // String の候補。空なら任意の文字列。
};

struct EventDesc
{
    std::string name;
    std::string description;
    EventScope defaultScope = EventScope::Scene;
    std::vector<EventFieldDesc> fields;

    bool operator==(const EventDesc&) const = default;
    static bool ValidName(std::string_view name);
    void Validate() const;
    void ValidatePayload(const EventPayload& payload) const;
    // フィルターでは必須項目の一部だけを指定できる。
    void ValidateConditions(const EventPayload& conditions) const;
};

} // namespace toy::kit
