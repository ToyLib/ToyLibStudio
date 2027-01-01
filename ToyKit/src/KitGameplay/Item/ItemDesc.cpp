#include "KitCore/Application/Icon.h"
#include "KitGameplay/Item/ItemDesc.h"
#include "KitCore/Project/DefinitionPaths.h"
#include <stdexcept>
namespace toy::kit {
void ItemDesc::Validate() const
{
    if (!DefinitionPaths::ValidId(id) || name.find_first_not_of(" \t\r\n") == std::string::npos || maxStack < 1)
    {
        throw std::invalid_argument("Invalid item ID, name or stack limit: " + id);
    }
    if (use && !effect::Valid(use->effects))
    {
        throw std::invalid_argument("Invalid item effects: " + id);
    }
    ValidateIcon(icon);
}
}
