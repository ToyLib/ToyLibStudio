#include "KitStudio/StudioPaths.h"
#include "SnowEnemies.h"
#include "KitCharacter/CharacterFactory.h"

namespace onitaiji {

// 素早く踏み込み、攻撃後はすぐ離れることが多い。
std::unique_ptr<toy::kit::TypedAgent<toy::kit::Character>> MakeDino(
    toy::Application* app, const Vector3& pos, toy::kit::Prefab* target)
{
    const auto loaded = toy::kit::character::LoadCharacter(*app, toy::kit::StudioPaths::Character("Dino"));
    if (!loaded) return nullptr;
    const auto& c = *loaded;

    /* 手動設定の場合は、上の3行を次のコードに置き換える。
    toy::kit::character::CharacterData c;
    c.id = "Dino";
    c.name = "ディノ";
    c.role = toy::kit::character::CharacterRole::Enemy;
    c.model = "ToyKit/Models/Monsters/Big/Dino.gltf";
    c.appearance.font = "ToyKit/Font/rounded-mplus-1c-bold.ttf";
    c.appearance.nameHeight = 4.2f;
    c.appearance.candidateTexture = toy::kit::StudioPaths::Texture("UI/candidate.png");
    c.appearance.lockedTexture = toy::kit::StudioPaths::Texture("UI/lockon.png");
    c.body.scale = {0.38f, 1.0f, 0.87f};
    c.fov = 90.0f;
    c.sight = 20.0f;
    c.behavior.disengageDistance = 40.0f;
    c.behavior.personality.moveSpeed = 9.0f;
    c.behavior.personality.retreatSec = 1.0f;
    c.behavior.personality.retreatChance = 0.75f;
    c.behavior.standard.routine = toy::kit::character::Routine::Idle;
    c.behavior.standard.trigger = toy::kit::character::CombatTrigger::OnSight;
    */

    return CreateEnemy(c, app, pos, target);
}

// 遅いが退きにくく、踏みとどまって戦う。
std::unique_ptr<toy::kit::TypedAgent<toy::kit::Character>> MakeOrc(
    toy::Application* app, const Vector3& pos, toy::kit::Prefab* target)
{
    const auto loaded = toy::kit::character::LoadCharacter(*app, toy::kit::StudioPaths::Character("Orc"));
    if (!loaded) return nullptr;
    const auto& c = *loaded;

    /* 手動設定の場合は、上の3行を次のコードに置き換える。
    toy::kit::character::CharacterData c;
    c.id = "Orc";
    c.name = "オーク";
    c.role = toy::kit::character::CharacterRole::Enemy;
    c.model = "ToyKit/Models/Monsters/Big/Orc.gltf";
    c.appearance.font = "ToyKit/Font/rounded-mplus-1c-bold.ttf";
    c.appearance.nameHeight = 4.2f;
    c.appearance.candidateTexture = toy::kit::StudioPaths::Texture("UI/candidate.png");
    c.appearance.lockedTexture = toy::kit::StudioPaths::Texture("UI/lockon.png");
    c.fov = 90.0f;
    c.hp = 50;
    c.damage = 15;
    c.behavior.disengageDistance = 30.0f;
    c.behavior.personality.moveSpeed = 5.0f;
    c.behavior.personality.attackCooldownSec = 1.6f;
    c.behavior.personality.strafeSpeed = 2.0f;
    c.behavior.personality.retreatChance = 0.15f;
    c.behavior.personality.lowHpRetreatChance = 0.3f;
    c.behavior.standard.routine = toy::kit::character::Routine::Idle;
    c.behavior.standard.trigger = toy::kit::character::CombatTrigger::OnSight;
    */

    return CreateEnemy(c, app, pos, target);
}

} // namespace onitaiji
