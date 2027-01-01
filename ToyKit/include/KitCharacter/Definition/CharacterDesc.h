#pragma once

#include "KitGameplay/InteractionSpec.h"
#include "KitGameplay/GameplayEffect.h"
#include "KitEvent/SceneSlotDesc.h"
#include "Physics/Knockback.h"
#include "KitCharacter/Definition/CharacterMarker.h"
#include "KitLight/LocalLightDesc.h"
#include "KitCharacter/Motion/MotionTable.h"
#include "KitCharacter/Control/PlayerControlDesc.h"

#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <stdexcept>
#include "Utils/IntParameters.h"
#include <string>
#include <vector>
#include <variant>
#include <ranges>
#include <algorithm>

namespace toy { class Actor; class PointLightComponent; }

namespace toy::kit {

// offset は元モデルの単位で、キャラクターの scale に追従する。scale の倍率は掛からない。
struct Collider
{
    bool operator==(const Collider&) const = default;
    std::array<float, 3> offset{0, 0, 0};
    std::array<float, 3> scale{1, 1, 1};
};

// bone が空ならモデル境界箱からの相対指定。ボーン基準では offset は中心、scale は半径。
struct HurtboxDesc
{
    bool operator==(const HurtboxDesc&) const = default;
    std::string id{"body"};
    std::string bone;
    Collider box;
    float damageMultiplier{1.f};
};

struct HitboxDesc
{
    bool operator==(const HitboxDesc&) const = default;
    std::string id{"attack"};
    std::string bone;
    Collider box{{0, 0, .6f}, {.6f, 1, .6f}};
};

struct HitWindow
{
    bool operator==(const HitWindow&) const = default;
    int clip{};
    float start{};
    float end{1.f};
    std::vector<std::string> hitboxes;
};

enum class CharacterRole { None, Player, NPC, Enemy, Companion };

inline constexpr float DefaultTurnSpeedDegPerSec = 720.f;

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
    bool fitToGroundPlane{true};
    std::string rootBone;
    float nameHeight{4};
    bool useSceneNameBoard{true};
    float nameMaxDistance{}; // 0: 常時表示
    float nameFadeDistance{}; // 最大距離の手前でフェードする幅
    bool toon{};
    float contour{1};
    int fontSize{40};
    std::array<float, 3> invulnerableGlowColor{0, 0, 0};
    std::array<float, 3> nameColor{1, 0, 0};
    bool nameOutline{};
    bool showHpOnNameBoard{true};
    std::vector<CharacterLightDesc> lights;
};

// fov は度数。nearDistance の範囲内は向きにかかわらず検知する。
struct VisionDesc
{
    bool operator==(const VisionDesc&) const = default;
    float fov{60};
    float distance{15};
    float nearDistance{4};
    bool requireLOS{};
};

// 攻撃判定と相手へ渡す値。個体の状態は parameters で独立して指定する。
struct CombatDesc
{
    bool operator==(const CombatDesc&) const = default;
    IntParameters hitParameters;
    std::vector<HitboxDesc> hitboxes{HitboxDesc{}};
    std::vector<HitWindow> windows;
    toy::Knockback knockback;
};

struct ResourceDesc
{
    float maximum{100};
    float regenPerSecond{};
    bool operator==(const ResourceDesc&) const = default;
};

enum class SkillCategory { Physical, Magic };
enum class SkillType { Melee, Heal, FireProjectile };

struct SkillSound
{
    std::string path;
    float volume{1};
    bool operator==(const SkillSound&) const = default;
};

// ID は Behavior から要求する名前。実行中の残量・待ち時間は定義に保持しない。
struct SkillDesc
{
    std::string id;
    SkillType type{SkillType::Melee};
    float start{.3f}, end{.55f};
    bool trail{};
    SkillSound cast, hit;
    float range{3}, approach{}, hitStop{}, flashSeconds{};
    std::string light;
    std::string resource, projectile;
    std::string motion;
    SkillCategory category{SkillCategory::Physical};
    std::string name, description, icon;
    int sortOrder{};
    bool usableFromMenu{};
    std::vector<GameplayEffectDesc> effects;
    std::optional<int> damage; // 技ごとに飛翔体のダメージを上書きする場合だけ指定。
    float cost{}, cooldown{}, forward{}, height{};
    bool requireTarget{};
    bool operator==(const SkillDesc&) const = default;
};

//=============================================================================
// CharacterDesc
//  C++ と JSON で共有する作品のキャラクター定義。外見や当たり判定に加え、役割ごとの操作や行動設定を保持する。
//=============================================================================
struct FlightDesc
{
    bool operator==(const FlightDesc&) const = default;
    float height{2.5f};
    float riseSpeed{5.f};
    float fallSpeed{5.f};
};

struct RushDesc
{
    std::string id{"ToyKit.Rush"};
    bool operator==(const RushDesc&) const = default;
    float speed{18.f};
    float duration{.8f};
    float stopDistance{1.5f};
    float minDistance{};
    float maxDistance{}; // 0 なら開始距離の上限なし
    float cooldownSec{};
    bool tracking{};
    bool requireClearPath{true};
    Knockback knockback{};
    SkillSound sound{};
};

struct ProjectileAttackDesc
{
    std::string id{"ToyKit.ProjectileAttack"};
    bool operator==(const ProjectileAttackDesc&) const = default;
    std::string projectile{};
    int count{1};
    float firstShot{.38f};
    float interval{.12f}; // モーションの正規化時間
    float height{1.2f};
    float minDistance{};
    float duration{1.f}; // インスペクター用の目安
    std::optional<float> cooldownSec{}; // 省略時は State の攻撃間隔
    bool lockDirection{};
    bool airborne{};
    SkillSound sound{};
};

// 引数と処理を提供元から継承する割り当て。設定を持つ技は専用型を使う。
struct CastSeconds
{
    std::string charge{"idle"}, release{"idle"};
    float blend{.12f}, windup{1.f}, recovery{.4f};
    bool operator==(const CastSeconds&) const = default;
};

struct CastMotion
{
    std::string motion{"attack"};
    float hitStart{.35f}, hitEnd{.8f}, firstShot{.35f};
    bool useHitbox{};
    bool operator==(const CastMotion&) const = default;
};

struct CastDesc
{
    std::string id, effect{"ToyKit.Projectile"}, projectile;
    float originHeight{1.4f};
    bool cancelOnDamage{true};
    std::variant<CastSeconds, CastMotion> timing{CastSeconds{}};
    int waves{1};
    float interval{};
    bool operator==(const CastDesc&) const = default;
};

struct GuardDesc
{
    std::string id{"ToyKit.Guard"};
    float angleDeg{120.f};
    float reduction{.75f};
    float startup{.1f};
    std::string motion;

    bool ValidSettings() const
    {
        return angleDeg > 0.f && angleDeg <= 360.f && reduction > 0.f && reduction <= 1.f &&
               std::isfinite(startup) && startup >= 0.f;
    }

    bool operator==(const GuardDesc&) const = default;
};

struct DodgeWindow
{
    float start{}, end{};
    bool operator==(const DodgeWindow&) const = default;
};

struct DodgeDesc
{
    std::string id{"ToyKit.Dodge"};
    float distance{2.f};
    float duration{.25f};
    float recovery{.1f};
    float cooldown{.6f};
    std::string motion;
    std::optional<DodgeWindow> invulnerable{};
    bool ValidTimingAndDistance() const
    {
        return std::isfinite(distance) && distance > 0.f && std::isfinite(duration) && duration > 0.f &&
               std::isfinite(recovery) && recovery >= 0.f && std::isfinite(duration + recovery) &&
               std::isfinite(cooldown) && cooldown >= 0.f &&
               (!invulnerable || (0.f <= invulnerable->start && invulnerable->start < invulnerable->end &&
                                   invulnerable->end <= duration));
    }

    bool operator==(const DodgeDesc&) const = default;
};

struct PresetActionDesc
{
    std::string id;
    std::string preset;
    bool operator==(const PresetActionDesc&) const = default;
};

// 開始距離は State の combat.attackRange。ここでは開始後の移動だけを指定する。
struct MeleeApproach
{
    float stopDistance{1.25f};
    float maxDistance{1.f};
    float returnRatio{};

    bool Valid() const
    {
        return std::isfinite(stopDistance) && stopDistance >= 0.f &&
               std::isfinite(maxDistance) && maxDistance > 0.f &&
               returnRatio >= 0.f && returnRatio <= 1.f;
    }

    bool operator==(const MeleeApproach&) const = default;
};

struct WindowMeleeDesc
{
    std::string id;
    std::string motion;
    std::string description{};
    std::optional<MeleeApproach> approach{};
    bool operator==(const WindowMeleeDesc&) const = default;
};

struct LeapAttackDesc
{
    std::string id;
    std::string motion;
    std::string description{};
    float startRange{7.f};
    MeleeApproach approach{4.f, 3.f, 0.f};
    bool operator==(const LeapAttackDesc&) const = default;
};

struct MotionPlayback
{
    float blendIn{.1f};
    float blendOut{};
    bool loop{};
    bool operator==(const MotionPlayback&) const = default;
};

struct TargetedMotion
{
    bool operator==(const TargetedMotion&) const = default;
};

struct PlayMotionDesc
{
    std::string id;
    std::string motion;
    std::string description{};
    std::variant<MotionPlayback, TargetedMotion> mode{};
    bool operator==(const PlayMotionDesc&) const = default;
};

struct ApplyEffectDesc
{
    std::string id;
    std::string effect;
    std::string description{};
    bool operator==(const ApplyEffectDesc&) const = default;
};

struct AreaAttackDesc
{
    std::string id;
    std::string motion;
    float radius{3.f};
    float height{1.5f};
    float activation{.5f};
    int damage{1};
    bool atTarget{};
    std::string description{};
    bool operator==(const AreaAttackDesc&) const = default;
};

struct CombatHealDesc
{
    std::string id;
    enum class Target { Self, Ally, Area };
    std::string motion;
    Target target{Target::Ally};
    float range{5.f};
    float height{1.5f};
    float activation{.3f};
    std::vector<GameplayEffectDesc> effects{{GameplayEffectType::HealHP, 10}};
    std::string resource{};
    float cost{}, cooldown{};
    std::string description{};
    bool operator==(const CombatHealDesc&) const = default;
};

using ActionBindingDesc = std::variant<SkillDesc, CombatHealDesc, AreaAttackDesc, ApplyEffectDesc, RushDesc, ProjectileAttackDesc, PresetActionDesc, WindowMeleeDesc, DodgeDesc, GuardDesc, CastDesc, LeapAttackDesc, PlayMotionDesc>;

inline const std::string& ActionId(const ActionBindingDesc& binding)
{
    return std::visit([](const auto& value) -> const std::string& { return value.id; }, binding);
}

inline std::string ActionPreset(const ActionBindingDesc& binding)
{
    if (const auto* action = std::get_if<PresetActionDesc>(&binding))
    {
        return action->preset;
    }
    if (std::holds_alternative<ApplyEffectDesc>(binding))
    {
        return "ApplyEffect";
    }
    if (std::holds_alternative<AreaAttackDesc>(binding))
    {
        return "AreaAttack";
    }
    if (std::holds_alternative<CombatHealDesc>(binding))
    {
        return "Heal";
    }
    if (std::holds_alternative<PlayMotionDesc>(binding))
    {
        return "PlayMotion";
    }
    if (std::holds_alternative<LeapAttackDesc>(binding))
    {
        return "LeapAttack";
    }
    if (std::holds_alternative<CastDesc>(binding))
    {
        return "Cast";
    }
    if (std::holds_alternative<GuardDesc>(binding))
    {
        return "Guard";
    }
    if (std::holds_alternative<DodgeDesc>(binding))
    {
        return "Dodge";
    }
    if (std::holds_alternative<RushDesc>(binding))
    {
        return "Rush";
    }
    if (std::holds_alternative<ProjectileAttackDesc>(binding))
    {
        return "ProjectileAttack";
    }
    if (const auto* skill = std::get_if<SkillDesc>(&binding))
    {
        if (skill->type == SkillType::FireProjectile)
        {
            return "FireProjectile";
        }
        if (skill->type == SkillType::Heal)
        {
            return "Heal";
        }
    }
    return "Melee";
}

struct CharacterDesc
{
    bool operator==(const CharacterDesc&) const = default;
    std::string model;
    IntParameters parameters;
    std::map<std::string, ResourceDesc> resources;
    std::vector<ActionBindingDesc> actions;
    std::vector<CharacterMarker> markers;
    std::string footstepSound;
    float footstepVolume{1.0f};
    bool invulnerableDuringAttack{};
    bool enableGroundPose{};
    std::optional<FlightDesc> flight;
    std::string id;
    std::string name;
    float scale{1};
    float yaw{180};
    Collider body;
    std::vector<HurtboxDesc> hurtboxes{HurtboxDesc{}};
    VisionDesc vision;
    std::optional<CombatDesc> combat;
    std::string stateGraph;
    std::optional<InteractionSpec> interaction;
    std::vector<SceneSlotDesc> sceneSlots;
    MotionTable motions{.idle = 3, .walk = 10, .run = 9, .attack = 8, .hitReact = 2, .death = 0};
    AppearanceDesc appearance;
    CharacterRole role{CharacterRole::None};
    std::optional<PlayerControlDesc> player;
    float turnSpeedDegPerSec{DefaultTurnSpeedDegPerSec}; // Agent の旋回速度。0 なら即時旋回。

    template<class T>
    auto ActionsOf() const
    {
        return actions | std::views::filter([](const auto& item) { return std::holds_alternative<T>(item); })
                       | std::views::transform([](const auto& item) -> const T& { return std::get<T>(item); });
    }

    template<class T>
    const T* FindAction() const
    {
        for (const auto& item : actions)
        {
            if (const auto* value = std::get_if<T>(&item))
            {
                return value;
            }
        }
        return nullptr;
    }

    template<class T>
    T* FindAction()
    {
        for (auto& item : actions)
        {
            if (auto* value = std::get_if<T>(&item))
            {
                return value;
            }
        }
        return nullptr;
    }

    template<class T>
    T& AddAction()
    {
        return std::get<T>(actions.emplace_back(T{}));
    }

    template<class T>
    void RemoveActions()
    {
        std::erase_if(actions, [](const auto& item) { return std::holds_alternative<T>(item); });
    }

    bool UsesAgentMovement() const
    {
        return role == CharacterRole::NPC || role == CharacterRole::Enemy || role == CharacterRole::Companion;
    }

    PlayerControlDesc ResolvePlayer() const
    {
        return player.value_or(PlayerControlDesc{});
    }

    ResolvedMotions ResolveMotions() const
    {
        return character::ResolveMotions(motions);
    }

    bool ResolveLockOn() const
    {
        return role == CharacterRole::Player && ResolvePlayer().lockOn.value_or(combat.has_value());
    }

    // 必須項目は代替先まで解決して検証する。未使用の割り当ても保存する。
    bool RequiresMotion(MotionKey key) const
    {
        switch (key)
        {
        case MotionKey::Idle:
        case MotionKey::Flee:
            return true;
        case MotionKey::Run:
            return role == CharacterRole::Player;
        case MotionKey::Wander:
        case MotionKey::Chase:
            return role == CharacterRole::NPC || combat.has_value();
        case MotionKey::ReturnHome:
        case MotionKey::Retreat:
        case MotionKey::Strafe:
        case MotionKey::Attack:
        case MotionKey::HitReact:
        case MotionKey::Death:
            return combat.has_value();
        case MotionKey::TakeOff:
        case MotionKey::Glide:
        case MotionKey::Hover:
        case MotionKey::Land:
            return flight.has_value();
        case MotionKey::ProjectileAttack:
            return FindAction<ProjectileAttackDesc>() != nullptr;
        default:
            return false;
        }
    }
};

} // namespace toy::kit
