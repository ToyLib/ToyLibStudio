#include "KitStudio/StudioPaths.h"
#include "FieldNPCs.h"
#include "KitCharacter/CharacterFactory.h"

namespace onitaiji {

std::unique_ptr<toy::kit::IAgent> MakeNoriko(
    toy::Application* app, const Vector3& pos, toy::kit::Prefab* target)
{
    const auto loaded = toy::kit::character::LoadCharacter(*app, toy::kit::StudioPaths::Character("Noriko"));
    if (!loaded) return nullptr;
    const auto& c = *loaded;

    /* 手動設定の場合は、上の3行を次のコードに置き換える。
    toy::kit::character::CharacterData c;
    c.id = "Noriko";
    c.stateGraph = c.id;
    c.name = "海苔子";
    c.role = toy::kit::character::CharacterRole::NPC;
    c.model = toy::kit::StudioPaths::Model("Field/noriko.glb");
    c.hasCombat = false;
    c.enableGroundPose = true;
    c.scale = 1.0f;
    c.appearance.font = "ToyKit/Font/rounded-mplus-1c-bold.ttf";
    c.appearance.nameHeight = 3.0f;
    c.appearance.rootBone = "Hip";
    c.body.scale = {0.7f, 1.0f, 0.7f};
    c.sight = 10.0f;
    c.behavior.flee.moveSpeed = 4.0f;
    c.behavior.flee.loseDistance = 22.0f;
    c.behavior.flee.stopRange = 0.0f;
    c.motions.idle = 0;
    c.motions.flee = 1;
    */

    return CreateNPC(c, app, pos, target);
}

} // namespace onitaiji
