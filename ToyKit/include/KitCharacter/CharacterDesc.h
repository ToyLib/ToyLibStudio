#pragma once

#include "Physics/Knockback.h"
#include "KitCharacter/CharacterMarker.h"
#include "KitLight/LocalLightDesc.h"
#include "KitCharacter/MotionDesc.h"
#include "KitCharacter/Control/PlayerControlDesc.h"

#include <array>
#include <optional>
#include <stdexcept>
#include "Utils/IntParameters.h"
#include <string>
#include <vector>

namespace toy::kit {

// offset は元モデルの単位で、キャラクターの scale に追従する。scale の倍率は掛からない。
struct Collider
{
    bool operator==(const Collider&) const = default;
    std::array<float, 3> offset { 0, 0, 0 };
    std::array<float, 3> scale  { 1, 1, 1 };
};

enum class CharacterRole { None, Player, NPC, Enemy, Companion };

constexpr bool SupportsAgentMovement(CharacterRole role)
{
    return role == CharacterRole::NPC || role == CharacterRole::Enemy || role == CharacterRole::Companion;
}

struct AgentMovementDesc
{
    bool operator==(const AgentMovementDesc&) const = default;
    float turnSpeed { 720.f }; // 度/秒。0 で即時旋回。
};

enum class CombatRequirement { Forbidden, Optional, Required };

constexpr CombatRequirement CombatRequirementFor(CharacterRole role)
{
    switch (role)
    {
    case CharacterRole::None:
    case CharacterRole::NPC:
        return CombatRequirement::Forbidden;
    case CharacterRole::Player:
        return CombatRequirement::Optional;
    case CharacterRole::Enemy:
    case CharacterRole::Companion:
        return CombatRequirement::Required;
    }
    throw std::invalid_argument("Invalid character role");
}

namespace character {
inline constexpr const char* RoleNames[] = {"None", "Player", "NPC", "Enemy", "Companion"};
} // namespace character

// bone が空なら Actor、指定時はボーンを基準に position と target を解釈する。
struct CharacterLightDesc
{
    bool operator==(const CharacterLightDesc&) const = default;
    std::string bone;
    LocalLightDesc light;
};

void SyncCharacterLights(Actor& actor, const std::vector<CharacterLightDesc>& lights,
                         std::vector<PointLightComponent*>& slots);

// 表示設定。パスはアセットルートからの相対指定だけを受け付ける。
struct AppearanceDesc
{
    bool operator==(const AppearanceDesc&) const = default;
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
    std::vector<CharacterLightDesc> lights;
};

// fov は度数。nearDistance の範囲内は向きにかかわらず検知する。
struct VisionDesc
{
    bool operator==(const VisionDesc&) const = default;
    float fov { 60 };
    float distance { 15 };
    float nearDistance { 4 };
    bool requireLOS { false };
};

// 攻撃判定と相手へ渡す値。個体の状態は parameters で独立して指定する。
struct CombatDesc
{
    bool operator==(const CombatDesc&) const = default;
    IntParameters hitParameters;
    Collider attack { {0, 0, 0.6f}, {0.6f, 1, 0.6f} };
    toy::Knockback knockback;
};

//=============================================================================
// CharacterDesc
//  C++ と JSON で共有する作品のキャラクター定義。外見や当たり判定に加え、役割ごとの操作や行動設定を保持する。
//=============================================================================
struct CharacterDesc
{
    bool operator==(const CharacterDesc&) const = default;
    std::string model;
    IntParameters parameters;
    std::vector<CharacterMarker> markers;
    std::string footstepSound;
    float footstepVolume  { 1.0f };
    bool enableGroundPose { false };
    std::string id;
    std::string name;
    float scale    { 1 };
    float yaw      { 180 };
    Collider body;
    VisionDesc vision;
    std::optional<CombatDesc> combat;
    std::string stateGraph;
    MotionDesc motions;
    AppearanceDesc appearance;
    CharacterRole role { CharacterRole::None };
    std::optional<PlayerControlDesc> player;
    std::optional<AgentMovementDesc> movement; // 未指定なら従来の移動方式。

    PlayerControlDesc ResolvePlayer() const
    {
        return player.value_or(PlayerControlDesc{});
    }

    PlayerMotions ResolvePlayerMotions() const
    {
        const auto overrides = ResolvePlayer().motions;
        const int idle = overrides.idle.value_or(motions.idle);
        const int run = overrides.run.value_or(combat ? motions.chase : motions.flee);
        return {
            .idle = idle,
            .run = run,
            .jump = overrides.jump.value_or(idle),
            .lockOnMove = overrides.lockOnMove.value_or(combat ? motions.strafe : run),
            .attack = overrides.attack.value_or(combat ? motions.attack : idle),
            .hitReact = overrides.hitReact.value_or(combat ? motions.hitReact : idle),
            .death = overrides.death.value_or(combat ? motions.death : idle),
        };
    }

    bool ResolveLockOn() const
    {
        return role == CharacterRole::Player && ResolvePlayer().lockOn.value_or(combat.has_value());
    }

    // 保存や検証の対象になるクリップを判定する。非戦闘 NPC でも徘徊と追跡の設定は残す。
    bool UsesMotion(const character::MotionBinding& binding) const
    {
        return binding.AppliesTo(combat.has_value()) || (role == CharacterRole::NPC &&
            (binding.member == &MotionDesc::wander || binding.member == &MotionDesc::chase));
    }
};

} // namespace toy::kit
