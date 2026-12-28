#include "KitEvent/EventDesc.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <string_view>

namespace toy::kit {
namespace {
template<class Enum>
Enum ParseEnum(std::string_view value, const auto& names)
{
    auto it = std::ranges::find(names, value);
    if (it == names.end())
    {
        throw std::invalid_argument("Unknown event scope or type: " + std::string(value));
    }
    return static_cast<Enum>(it - names.begin());
}
}

const char* ToString(EventScope scope) { return EventScopeNames.at(static_cast<size_t>(scope)); }
const char* ToString(EventFieldType type) { return EventFieldTypeNames.at(static_cast<size_t>(type)); }
EventScope ParseEventScope(std::string_view name) { return ParseEnum<EventScope>(name, EventScopeNames); }
EventFieldType ParseEventFieldType(std::string_view name) { return ParseEnum<EventFieldType>(name, EventFieldTypeNames); }

namespace {
bool Upper(char c) { return 'A' <= c && c <= 'Z'; }
bool Lower(char c) { return 'a' <= c && c <= 'z'; }

bool Identifier(std::string_view word, bool pascal)
{
    if (word.empty() || !(pascal ? Upper(word.front()) : Lower(word.front())))
    {
        return false;
    }
    return std::ranges::all_of(word, [](char c) {
        return Upper(c) || Lower(c) || ('0' <= c && c <= '9');
    });
}

bool Matches(const EventFieldDesc& field, const EventValue& value)
{
    switch (field.type)
    {
        case EventFieldType::Boolean: return std::holds_alternative<bool>(value);
        case EventFieldType::Integer: return std::holds_alternative<std::int64_t>(value);
        case EventFieldType::Number:
            if (const auto* number = std::get_if<double>(&value))
            {
                return std::isfinite(*number);
            }
            return false;
        case EventFieldType::String:
            if (const auto* text = std::get_if<std::string>(&value))
            {
                return field.choices.empty() || std::ranges::find(field.choices, *text) != field.choices.end();
            }
            return false;
    }
    return false;
}
} // namespace

bool EventDesc::ValidName(std::string_view id)
{
    const auto dot = id.find('.');
    return dot != id.npos && Identifier(id.substr(0, dot), true) && Identifier(id.substr(dot + 1), true);
}

void EventDesc::Validate() const
{
    if (!ValidName(name))
    {
        throw std::invalid_argument("Expected Category.EventName: " + name);
    }
    if (defaultScope < EventScope::Game || defaultScope > EventScope::Broadcast)
    {
        throw std::invalid_argument("Invalid default scope: " + name);
    }

    std::set<std::string> keys;
    for (const auto& field : fields)
    {
        if (!Identifier(field.name, false) || !keys.insert(field.name).second)
        {
            throw std::invalid_argument(name + ": invalid or duplicate field " + field.name);
        }
        if (field.type < EventFieldType::Boolean || field.type > EventFieldType::String ||
            (!field.choices.empty() && field.type != EventFieldType::String))
        {
            throw std::invalid_argument(name + ": invalid field type or choices for " + field.name);
        }
        std::set<std::string> values;
        for (const auto& choice : field.choices)
        {
            if (choice.empty() || !values.insert(choice).second)
            {
                throw std::invalid_argument(name + ": invalid or duplicate choice for " + field.name);
            }
        }
    }
}

void EventDesc::ValidateConditions(const EventPayload& conditions) const
{
    for (const auto& [key, value] : conditions)
    {
        const auto field = std::ranges::find(fields, key, &EventFieldDesc::name);
        if (field == fields.end())
        {
            throw std::invalid_argument(name + ": unknown field " + key);
        }
        if (!Matches(*field, value))
        {
            throw std::invalid_argument(name + ": invalid value for " + key);
        }
    }
}

void EventDesc::ValidatePayload(const EventPayload& payload) const
{
    ValidateConditions(payload);
    for (const auto& field : fields)
    {
        if (field.required && !payload.contains(field.name))
        {
            throw std::invalid_argument(name + ": missing field " + field.name);
        }
    }
}
} // namespace toy::kit
