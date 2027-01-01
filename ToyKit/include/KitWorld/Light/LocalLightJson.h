#pragma once
#include "KitWorld/Light/LocalLightDesc.h"

namespace toy::kit {
LocalLightDesc ParseLocalLight(const std::string& json);
std::string LocalLightJson(const LocalLightDesc& light);
}
