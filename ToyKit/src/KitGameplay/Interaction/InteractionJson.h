#pragma once
#include "KitGameplay/Interaction/InteractionSpec.h"
#include "../../JsonKeys.h"

namespace toy::kit::detail {

inline InteractionSpec ReadInteraction(const nlohmann::json& entry)
{
    CheckKeys(entry, {"enabled", "radius", "prompt", "requireGrounded", "signal", "itemId"});
    InteractionSpec spec{entry.value("enabled", false), entry.value("radius", 2.f),
        entry.at("prompt").get<std::string>(), entry.value("requireGrounded", false),
        entry.at("signal").get<std::string>(), entry.value("itemId", std::string{})};
    if (!spec.IsCollect() && entry.contains("itemId"))
    {
        throw std::invalid_argument("itemId requires Item.Collected");
    }
    spec.Validate();
    return spec;
}

inline nlohmann::json WriteInteraction(const InteractionSpec& spec)
{
    spec.Validate();
    nlohmann::json value{{"enabled", spec.enabled}, {"radius", spec.radius}, {"prompt", spec.prompt},
                         {"requireGrounded", spec.requireGrounded}, {"signal", spec.signal}};
    if (spec.IsCollect())
    {
        value["itemId"] = spec.itemId;
    }
    return value;
}

} // namespace toy::kit::detail
