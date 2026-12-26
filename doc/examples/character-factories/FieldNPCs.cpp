#include "KitCore/DefinitionPaths.h"
#include "FieldNPCs.h"
#include "KitCharacter/CharacterFactory.h"

namespace onitaiji {

std::unique_ptr<toy::kit::IAgent> MakeNoriko(
    toy::Application* app, const Vector3& pos, toy::kit::Prefab* target)
{
    const auto loaded = toy::kit::character::LoadCharacter(*app, toy::kit::DefinitionPaths::Character("Noriko"));
    if (!loaded)
    {
        return nullptr;
    }
    const auto& c = *loaded;

    return CreateNPC(c, app, pos, target);
}

} // namespace onitaiji
