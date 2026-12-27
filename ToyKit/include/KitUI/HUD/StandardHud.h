#pragma once
#include "KitUI/HUD/HudLayoutDesc.h"

namespace toy::kit::StandardHud {
struct Entry
{
    const char* displayName;
    HudSlotDesc preset;
};

const std::vector<Entry>& Catalog();
} // namespace toy::kit::StandardHud
