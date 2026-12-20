#pragma once

#include "Physics/Knockback.h"
#include "KitCharacter/CharacterMarker.h"
#include "KitCharacter/CharacterMotions.h"
#include "KitCharacter/Control/PlayerControlDesc.h"

#include <array>
#include <string>
#include <vector>

namespace toy::kit::character {

// offset は元モデルの単位で、キャラクターの scale に追従する。scale の倍率は掛からない。
struct Collider
{
    std::array<float, 3> offset { 0, 0, 0 };
    std::array<float, 3> scale  { 1, 1, 1 };
};

enum class CharacterRole { None, Player, NPC, Enemy, Companion };
inline constexpr const char* RoleNames[] = {"None", "Player", "NPC", "Enemy", "Companion"};

} // namespace toy::kit::character

namespace toy::kit {

// 表示設定。パスはアセットルートからの相対指定だけを受け付ける。
struct AppearanceDesc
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

// fov は度数。nearDistance の範囲内は向きにかかわらず検知する。
struct VisionDesc
{
    float fov { 60 };
    float distance { 15 };
    float nearDistance { 4 };
    bool requireLOS { false };
};

//=============================================================================
// CharacterDesc
//  C++ と JSON で共有する作品のキャラクター定義。外見や当たり判定に加え、役割ごとの操作や行動設定を保持する。
//=============================================================================
struct CharacterDesc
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
    character::Collider body;
    character::Collider attack     { {0, 0, 0.6f}, {0.6f, 1, 0.6f} };
    VisionDesc vision;
    int hp              { 30 };
    bool despawnOnDeath { true };
    toy::Knockback knockback;
    int damage { 10 };
    std::string stateGraph;
    character::CharacterMotions motions;
    AppearanceDesc appearance;
    character::CharacterRole role { character::CharacterRole::None };
    character::PlayerControlDesc player;

    // 保存や検証の対象になるクリップを判定する。非戦闘 NPC でも徘徊と追跡の設定は残す。
    bool UsesMotion(const character::MotionBinding& binding) const
    {
        return binding.AppliesTo(hasCombat) || (role == character::CharacterRole::NPC &&
            (binding.member == &character::CharacterMotions::wander || binding.member == &character::CharacterMotions::chase));
    }
};

} // namespace toy::kit
