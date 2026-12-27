#pragma once
#include "KitEvent/SceneSlotDesc.h"
#include "../JsonKeys.h"
#include <limits>

namespace toy::kit::detail {
inline EventPayload ReadFields(const nlohmann::json& fields)
{
    EventPayload result;
    if (!fields.is_object()) throw std::invalid_argument("Expected event fields object");
    for (const auto& [name, field] : fields.items())
    {
        if (field.is_boolean()) result[name] = field.get<bool>();
        else if (field.is_number_unsigned() && field.get<std::uint64_t>() > std::numeric_limits<std::int64_t>::max())
            throw std::invalid_argument("Integer out of range: " + name);
        else if (field.is_number_integer()) result[name] = field.get<std::int64_t>();
        else if (field.is_number_float()) result[name] = field.get<double>();
        else if (field.is_string()) result[name] = field.get<std::string>();
        else throw std::invalid_argument("Invalid event field: " + name);
    }
    return result;
}

inline nlohmann::json WriteFields(const EventPayload& fields)
{
    nlohmann::json result = nlohmann::json::object();
    for (const auto& [name, field] : fields)
        std::visit([&](const auto& value) { result[name] = value; }, field);
    return result;
}

inline EventFilter ReadFilter(const nlohmann::json& json)
{
    EventFilter result;
    result.event = json.at("event").get<std::string>();
    if (json.contains("count"))
    {
        const auto& count = json.at("count");
        if (!count.is_number_integer() || count < 1 || count > std::numeric_limits<int>::max())
            throw std::invalid_argument("Invalid count for " + result.event);
        result.count = count.get<int>();
    }
    if (json.contains("filter")) result.filter = ReadFields(json.at("filter"));
    return result;
}

inline void WriteFilter(nlohmann::json& json, const EventFilter& when)
{
    json["event"] = when.event;
    if (when.count != 1) json["count"] = when.count;
    if (!when.filter.empty()) json["filter"] = WriteFields(when.filter);
}

inline SceneSlotDesc ReadSceneSlot(const nlohmann::json& json)
{
    CheckKeys(json, {"event", "filter", "count", "sourceId", "selfOnly"});
    return {ReadFilter(json), json.value("sourceId", std::string{}), json.value("selfOnly", false)};
}

inline nlohmann::json WriteSceneSlot(const SceneSlotDesc& slot)
{
    nlohmann::json json;
    WriteFilter(json, slot.when);
    if (!slot.sourceId.empty()) json["sourceId"] = slot.sourceId;
    if (slot.selfOnly) json["selfOnly"] = true;
    return json;
}
}
