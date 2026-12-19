#pragma once

#include "CharacterFile.h"
#include "KitBehavior/Agent.h"
#include <functional>
#include <optional>
#include "Companion.h"
#include "KitCharacter/Behavior/CombatBehaviorDesc.h"

namespace toy::kit::character {

// Assets からの相対パスで1件読み込む。検証に失敗した場合はログを出して nullopt を返す。
std::optional<CharacterData> LoadCharacter(toy::Application& app, const std::filesystem::path& relativePath);

std::optional<CharacterData> LoadForRole(toy::Application& app, const std::filesystem::path& path,
                                        CharacterRole role);

// 生成する本体の型をシーン側で固定しなくて済むよう、NPC は IAgent 経由で受け取る。
using NPCFactory = std::function<std::unique_ptr<IAgent>(toy::Application*, const Vector3&, Prefab*)>;
using EnemyFactory = std::function<std::unique_ptr<TypedAgent<Character>>(toy::Application*, const Vector3&, toy::kit::Prefab*)>;
using CompanionFactory = std::function<std::unique_ptr<TypedAgent<Character>>(toy::Application*, const Vector3&, Prefab&)>;
CompanionFactory MakeCompanionFactory(std::filesystem::path path);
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

EnemyFactory MakeEnemyFactory(std::filesystem::path path, EnemyTargeting targeting = EnemyTargeting::Fixed);

// 身体と戦闘能力を反映する。所属チーム、索敵・ロックオンの有効化は呼び出し側で決める。
toy::kit::CharacterDesc MakeCharacterDesc(const CharacterData& c);

// 非戦闘 NPC は戦闘設定を使わない。
CharacterDesc MakeNPCDesc(const CharacterData& c);
CharacterDesc MakeCompanionDesc(const CharacterData& c);
CharacterDesc MakeEnemyDesc(const CharacterData& c, EnemyTargeting targeting);

// 生成前に足音などの身体設定を調整できる。引数への参照は呼び出し中だけ有効。
using PlayerBehaviorFactory = std::function<std::unique_ptr<toy::kit::IBehavior>(
    const PlayerControlDesc&, toy::kit::CharacterDesc&)>;

void BindPlayerCamera(toy::Application* app, toy::kit::Character& body);
toy::kit::CharacterDesc MakePlayerDesc(const CharacterData& c);
std::unique_ptr<Agent<Character>> CreatePlayer(const CharacterData& c, toy::Application* app, const AgentPlacement& placement = {},
                                     const PlayerBehaviorFactory& factory = {}, bool preview = false);

// 保存したパラメーターと今回の行動指定から、実行時の AI 設定を作る。
CombatBehaviorDesc MakeCombatBehaviorDesc(const CharacterData& c, RoutineData settings);

// 敵と仲間で初期姿勢・被弾・死亡の処理を共有する。
std::unique_ptr<Agent<Character>> MakeCombatAgent(toy::Application* app, const Vector3& position,
                                                 const CharacterDesc& body, const CharacterMotions& motions,
                                                 std::unique_ptr<IBehavior> behavior);
std::unique_ptr<Agent<Character>> MakeFighterAgent(const CharacterData& c, toy::Application* app,
    const Vector3& position, const CharacterDesc& body, Prefab* target, EnemyTargeting targeting);

// 独自AIは生成時にtargetを設定する。descは呼び出し中だけ有効。
using EnemyBehaviorFactory = std::function<std::unique_ptr<toy::kit::IBehavior>(
    const CombatBehaviorDesc&, toy::kit::Prefab*)>;

// Roleに応じた生成関数の選択は呼び出し側で行う。
std::unique_ptr<TypedAgent<Character>> CreateEnemy(const CharacterData& c, toy::Application* app,
                                   const Vector3& pos, toy::kit::Prefab* target,
                                   const EnemyBehaviorFactory& factory = {});
// v10 は登録された状態構成を使用。明示的に Routine を渡すオーバーロードは単一行動。
std::unique_ptr<IAgent> CreateNPC(const CharacterData& c, toy::Application* app,
                               const Vector3& pos, toy::kit::Prefab* target, bool luaPreview = false);

// ファイルの数値と、コードで選んだ動き方を組み合わせて生成する。
std::unique_ptr<Agent<Character>> CreateEnemy(const CharacterData& c, const RoutineData& settings, toy::Application* app,
                                        const Vector3& pos, toy::kit::Prefab* target);
// Lua の組み立て時はゲームの Assets ルートを渡す。CreateNPC はマウント先から取得する。
std::unique_ptr<IBehavior> BuildNPCBehavior(const CharacterData& c, Routine routine, Prefab* target,
                                             const std::filesystem::path& assets = {});
std::unique_ptr<IAgent> CreateNPC(const CharacterData& c, Routine routine, toy::Application* app,
                               const Vector3& pos, toy::kit::Prefab* target, bool luaPreview = false);

} // namespace toy::kit::character
