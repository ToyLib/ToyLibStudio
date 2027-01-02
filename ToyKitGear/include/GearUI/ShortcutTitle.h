#pragma once

#include "GearUI/Text.h"
#include "Input/ToolShortcuts.h"

namespace toy::kit::gear
{
inline std::string ShortcutTitle(const shortcut::Binding& binding)
{
    return std::string(Tr(binding.label)) + " (" + binding.name + ")";
}
}
