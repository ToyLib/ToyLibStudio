#pragma once
#include "KitWorld/Light/LocalLightDesc.h"
#include "Utils/JsonHelper.h"

namespace toy::kit {
void to_json(nlohmann::json& j, const LocalLightDesc& light);
void from_json(const nlohmann::json& j, LocalLightDesc& light);
}
