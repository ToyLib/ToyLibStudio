#pragma once

#include "Physics/Knockback.h"
#include "KitCharacter/CharacterMarker.h"
#include <vector>
#include "BehaviorData.h"
#include "KitCharacter/Control/PlayerControlDesc.h"

#include <array>
#include <string>
#include <filesystem>

namespace toy::kit::character {

// offset は元モデルの単位で、キャラクターの scale に追従する。scale の倍率は掛からない。
struct Collider
{
    std::array<float, 3> offset { 0, 0, 0 };
    std::array<float, 3> scale  { 1, 1, 1 };
};

// 表示設定。パスはアセットルートからの相対指定だけを受け付ける。
struct Appearance
{
    std::string font;
    std::string candidateTexture;
    std::string lockedTexture;
    bool fitToGroundPlane { true };
    std::string rootBone;
    float nameHeight               { 4 };
    bool useSceneNameBoard         { true };
    float nameMaxDistance          { 0.0f }; // 0: 常時表示
    float nameFadeDistance         { 0.0f }; // 最大距離の手前でフェードする幅
    bool toon                      { false };
    float contour                  { 1 };
    int fontSize                   { 40 };
    std::array<float, 3> nameColor { 1, 0, 0 };
    bool showHpOnNameBoard         { true };
};

enum class CharacterRole { None, Player, NPC, Enemy, Companion };
inline constexpr const char* RoleNames[] = {"None", "Player", "NPC", "Enemy", "Companion"};

// 追従の開始と停止、戦闘を切り上げてから合流するまでの距離をそれぞれ指定する。
struct CompanionDesc
{
    float followDistance    { 4.f };
    float stopDistance      { 2.f };
    float maxLeaderDistance { 20.f };
    float returnDistance    { 4.f };

    bool ValidRegroup() const
    {
        return returnDistance > 0 && returnDistance < maxLeaderDistance && maxLeaderDistance <= 100.f;
    }
    bool IsValid() const
    {
        return ValidRegroup() && stopDistance >= 0 && stopDistance < followDistance && followDistance <= returnDistance;
    }
};

//=============================================================================
// CharacterData
//  キャラクター定義ファイルの内容。外見や当たり判定に加え、役割ごとの操作や行動設定を保持する。
//=============================================================================
struct CharacterData
{
    std::string model;
    std::vector<CharacterMarker> markers;
    std::string footstepSound;
    float footstepVolume  { 1.0f };
    bool enableGroundPose { false };
    std::string id;
    std::string name;
    // 戦闘の数値（HP、攻撃力、攻撃判定、戦闘の性格）を持つか。敵か NPC かの扱いは生成するコードが決める。
    bool hasCombat { true };
    float scale    { 1 };
    float yaw      { 180 };
    Collider body;
    Collider attack     { {0, 0, 0.6f}, {0.6f, 1, 0.6f} };
    float fov           { 60 };
    float sight         { 15 };
    float nearDistance  { 4 };
    bool requireLOS     { false };
    int hp              { 30 };
    bool despawnOnDeath { true };
    toy::Knockback knockback;
    int damage { 10 };
    BehaviorData behavior;
    std::string stateGraph;
    std::vector<std::string> actions;
    CharacterMotions motions;
    Appearance appearance;
    CharacterRole role { CharacterRole::None };
    PlayerControlDesc player;
    CompanionDesc companion;

    // 保存や検証の対象になるクリップを判定する。非戦闘 NPC でも徘徊と追跡の設定は残す。
    bool UsesMotion(const MotionBinding& binding) const
    {
        return binding.AppliesTo(hasCombat) || (role == CharacterRole::NPC &&
            (binding.member == &CharacterMotions::wander || binding.member == &CharacterMotions::chase));
    }
};

// ゲームと Designer は同じ現行形式を読み込む。不正なデータは例外で通知する。
CharacterData ParseCharacter(const std::string& json);
CharacterData ReadCharacter(const std::filesystem::path& file);
void SaveCharacter(const std::filesystem::path& directory, const CharacterData& character, bool overwrite,
                   const std::filesystem::path& assets = {});

bool ValidMotions(const CharacterData& character, std::size_t clipCount);
bool ValidNPCScript(const std::string& script);
// 不正な相対パスや Scripts 以下のシンボリックリンクは空パスを返す。
std::filesystem::path NPCScriptPath(const std::filesystem::path& assets, const std::string& script);
bool ValidId(const std::string& id);
std::string CharacterJson(const CharacterData& character);

} // namespace toy::kit::character
