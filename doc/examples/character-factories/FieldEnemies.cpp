#include "KitStudio/StudioPaths.h"
#include "FieldEnemies.h"
#include "KitCharacter/CharacterFactory.h"

namespace onitaiji {

std::unique_ptr<toy::kit::TypedAgent<toy::kit::Character>> MakeCactoro(
    toy::Application* app, const Vector3& pos, toy::kit::Prefab* target)
{
    const auto loaded = toy::kit::character::LoadCharacter(*app, toy::kit::StudioPaths::Character("Cactoro"));
    if (!loaded) return nullptr;
    const auto& c = *loaded;

    /* 手動設定の場合は、上の3行を次のコードに置き換える。
    toy::kit::character::CharacterData c;
    c.id = "Cactoro";
    c.name = "サボテンくん";
    c.role = toy::kit::character::CharacterRole::Enemy;
    c.model = "ToyKit/Models/Monsters/Big/Cactoro.gltf";
    c.appearance.font = "ToyKit/Font/rounded-mplus-1c-bold.ttf";
    c.appearance.candidateTexture = toy::kit::StudioPaths::Texture("UI/candidate.png");
    c.appearance.lockedTexture = toy::kit::StudioPaths::Texture("UI/lockon.png");
    c.body.offset = {0.0f, 0.0f, 0.3237f};
    c.body.scale = {0.44f, 1.0f, 0.39f};
    c.fov = 56.0f;
    c.sight = 17.8f;
    c.attack.offset = {0.0f, 0.0f, 1.212f};
    c.behavior.standard.routine = toy::kit::character::Routine::Wander;
    c.behavior.standard.trigger = toy::kit::character::CombatTrigger::OnSight;
    */

    return CreateEnemy(c, app, pos, target);
}

std::unique_ptr<toy::kit::TypedAgent<toy::kit::Character>> MakeBunny(
    toy::Application* app, const Vector3& pos, toy::kit::Prefab* target)
{
    const auto loaded = toy::kit::character::LoadCharacter(*app, toy::kit::StudioPaths::Character("Bunny"));
    if (!loaded) return nullptr;
    const auto& c = *loaded;

    /* 手動設定の場合は、上の3行を次のコードに置き換える。
    toy::kit::character::CharacterData c;
    c.id = "Bunny";
    c.name = "ウサギ団";
    c.role = toy::kit::character::CharacterRole::Enemy;
    c.model = "ToyKit/Models/Monsters/Big/Bunny.gltf";
    c.appearance.font = "ToyKit/Font/rounded-mplus-1c-bold.ttf";
    c.appearance.candidateTexture = toy::kit::StudioPaths::Texture("UI/candidate.png");
    c.appearance.lockedTexture = toy::kit::StudioPaths::Texture("UI/lockon.png");
    c.appearance.toon = true;
    c.appearance.contour = 1.001f;
    c.body.scale = {0.34f, 0.82f, 0.89f};
    c.behavior.disengageDistance = 30.0f;
    c.behavior.standard.routine = toy::kit::character::Routine::Flee;
    c.behavior.standard.trigger = toy::kit::character::CombatTrigger::OnDamage;
    c.behavior.wanderRadius = 3.0f;
    */

    return CreateEnemy(c, app, pos, target);
}

} // namespace onitaiji
