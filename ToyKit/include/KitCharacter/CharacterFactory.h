#pragma once

#include "CharacterFile.h"
#include "KitBehavior/Agent.h"
#include <functional>
#include <optional>
#include "Companion.h"
#include "KitCharacter/Behavior/CombatBehaviorDesc.h"

namespace toy::kit::character {

// Assets からの相対パスで1件読み込む。検証に失敗した場合はログを出して nullopt を返す。
std::optional<CharacterDesc> LoadCharacter(toy::Application& app, const std::filesystem::path& relativePath);

std::optional<CharacterDesc> LoadForRole(toy::Application& app, const std::filesystem::path& path,
                                        CharacterRole role);

// 生成する本体の型をシーン側で固定しなくて済むよう、NPC は IAgent 経由で受け取る。
using NPCFactory = std::function<std::unique_ptr<IAgent>(toy::Application*, const Vector3&, Prefab*)>;
using EnemyFactory = std::function<std::unique_ptr<TypedAgent<Character>>(toy::Application*, const Vector3&, toy::kit::Prefab*)>;
using CompanionFactory = std::function<std::unique_ptr<TypedAgent<Character>>(toy::Application*, const Vector3&, Prefab&)>;
CompanionFactory MakeCompanionFactory(std::filesystem::path path,
                                      std::shared_ptr<runtime::CharacterDefinitions> definitions = {});
NPCFactory MakeNPCFactory(std::filesystem::path path);
// 標準 AI の追跡対象。Fixed は指定した個体に固定し、PlayerTeam はプレイヤー陣営から選び直す。
enum class EnemyTargeting { Fixed, PlayerTeam };

// プレイヤーと味方の索敵では同じ敵本体を候補にする。
inline toy::ColliderFilter EnemyBodyFilter()
{
    return { .allOf = toy::C_ENEMY_TEAM | toy::C_HURTBOX, .noneOf = toy::C_HITBOX };
}

inline toy::ColliderFilter EnemyVisionFilter(EnemyTargeting targeting)
{
    if (targeting == EnemyTargeting::PlayerTeam)
    {
        return { .allOf = toy::C_PLAYER_TEAM | toy::C_BODY, .noneOf = toy::C_HITBOX };
    }
    return { .anyOf = toy::C_BODY };
}

EnemyFactory MakeEnemyFactory(std::filesystem::path path, EnemyTargeting targeting = EnemyTargeting::Fixed,
                              std::shared_ptr<runtime::CharacterDefinitions> definitions = {});

// 身体と戦闘能力を反映する。所属チーム、索敵・ロックオンの有効化は呼び出し側で決める。
CharacterCreateInfo MakeCharacterCreateInfo(const CharacterDesc& c);

// 非戦闘 NPC は戦闘設定を使わない。
CharacterCreateInfo MakeNPCCreateInfo(const CharacterDesc& c);
CharacterCreateInfo MakeCompanionCreateInfo(const CharacterDesc& c);
CharacterCreateInfo MakeEnemyCreateInfo(const CharacterDesc& c, EnemyTargeting targeting);

void BindPlayerCamera(toy::Application* app, toy::kit::Character& body);
CharacterCreateInfo MakePlayerCreateInfo(const CharacterDesc& c);
std::unique_ptr<TypedAgent<Character>> CreateEnemy(const CharacterDesc& c, toy::Application* app,
                                                    const Vector3& pos, Prefab* target);
std::unique_ptr<IAgent> CreateNPC(const CharacterDesc& c, toy::Application* app,
                                  const Vector3& pos, Prefab* target);

} // namespace toy::kit::character
