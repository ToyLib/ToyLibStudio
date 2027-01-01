#pragma once
#include "KitEvent/Event.h"
#include <array>
#include <optional>
#include <vector>
#include <string_view>

namespace toy::kit {

enum class EventFieldType { Boolean, Integer, Number, String };

inline constexpr std::array EventScopeNames{"Game", "Scene", "Phase", "Self", "Target", "Broadcast"};
inline constexpr std::array EventFieldTypeNames{"Boolean", "Integer", "Number", "String"};
const char* ToString(EventScope scope);
const char* ToString(EventFieldType type);
EventScope ParseEventScope(std::string_view name);
EventFieldType ParseEventFieldType(std::string_view name);

struct EventFieldDesc
{
    std::string name;
    EventFieldType type{EventFieldType::String};
    bool operator==(const EventFieldDesc&) const = default;
    bool required{true};
    std::vector<std::string> choices; // String の候補。空なら任意の文字列。
};

// 発行時の指定。省略した配送範囲は登録済みのイベント定義から解決する。
struct EventEmissionDesc
{
    std::string event;
    EventPayload payload;
    std::optional<EventScope> scope;
    bool operator==(const EventEmissionDesc&) const = default;
};

struct EventDesc
{
    std::string name;
    std::string description;
    EventScope defaultScope{EventScope::Scene};
    std::vector<EventFieldDesc> fields;

    bool operator==(const EventDesc&) const = default;
    bool SupportsSelfSignal() const
    {
        if (defaultScope != EventScope::Self)
        {
            return false;
        }
        for (const auto& field : fields)
        {
            if (field.required)
            {
                return false;
            }
        }
        return true;
    }
    static bool ValidName(std::string_view name);
    void Validate() const;
    void ValidatePayload(const EventPayload& payload) const;
    // フィルターでは必須項目の一部だけを指定できる。
    void ValidateConditions(const EventPayload& conditions) const;
};

} // namespace toy::kit
