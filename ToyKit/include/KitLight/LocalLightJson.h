#pragma once
#include "KitLight/LocalLightDesc.h"

namespace toy::kit {
LocalLightDesc ParseLocalLight(const std::string& json);
std::string LocalLightJson(const LocalLightDesc& light);
}
