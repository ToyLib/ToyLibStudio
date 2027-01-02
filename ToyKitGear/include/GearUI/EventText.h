#pragma once

#include "GearUI/Text.h"
#include "KitEvent/EventDesc.h"

namespace toy::kit::gear
{
// イベントの送信先と照明の照射先を区別する。
inline const char* EventScopeText(EventScope scope)
{
    return Tr(scope == EventScope::Target ? "Target##Event" : ToString(scope));
}
}
