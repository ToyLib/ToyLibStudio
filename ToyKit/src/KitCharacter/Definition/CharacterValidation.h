#pragma once

#include "KitCharacter/Definition/ColliderLimits.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include <cmath>
#include <filesystem>
#include <set>
#include <stdexcept>

namespace toy::kit::detail {

inline void ValidateCharacterAsset(const std::string& text)
{
    const std::filesystem::path path(text);
    if (text.find('\0') != std::string::npos || path.has_root_path())
    {
        throw std::runtime_error("Invalid character asset path: " + text);
    }
    for (const auto& part : path)
    {
        if (part == "..")
        {
            throw std::runtime_error("Invalid character asset path: " + text);
        }
    }
}

inline void ValidateCollider(const Collider& box, bool boneLocal = false)
{
    // ボーン座標の半径はモデル境界の倍率と異なり、骨格の単位に依存する。
    const float minimum = ColliderLimits::MinimumScale(boneLocal);
    for (size_t i = 0; i < box.offset.size(); ++i)
    {
        if (!(box.offset[i] >= -ColliderLimits::kMaxOffset && box.offset[i] <= ColliderLimits::kMaxOffset &&
              box.scale[i] >= minimum && box.scale[i] <= ColliderLimits::kMaxScale))
        {
            throw std::runtime_error("Invalid character collider offset or scale.");
        }
    }
}

inline std::map<int, float> ResolveSpeeds(const CharacterDesc& desc, const character::MotionClips& clips)
{
    std::map<int, float> result;
    for (const auto& [name, speed] : desc.motionSpeeds)
    {
        const auto clip = clips.find(name);
        if (clip == clips.end() || !std::isfinite(speed) || speed <= 0.f ||
            !result.emplace(clip->second, speed).second)
        {
            throw std::invalid_argument("Invalid or duplicate motion speed: " + name);
        }
    }
    return result;
}

inline std::vector<toy::AnimationTransition> ResolveTransitions(const CharacterDesc& desc,
                                                                 const character::MotionClips& clips)
{
    std::vector<toy::AnimationTransition> result;
    std::set<std::pair<int, int>> pairs;
    for (const auto& rule : desc.motionTransitions)
    {
        const auto from = clips.find(rule.from);
        const auto to = clips.find(rule.to);
        if (from == clips.end() || to == clips.end() || from->second == to->second ||
            !pairs.emplace(from->second, to->second).second ||
            !std::isfinite(rule.blendSec) || rule.blendSec < 0.f)
        {
            throw std::invalid_argument("Invalid motion transition: " + rule.from + " -> " + rule.to);
        }
        result.push_back({from->second, to->second, rule.blendSec});
    }
    return result;
}

inline void ValidateMotionAssignments(const CharacterDesc& desc, const character::MotionClips& clips)
{
    ResolveSpeeds(desc, clips);
    ResolveTransitions(desc, clips);
    for (const auto& [key, clip] : desc.motions.custom)
    {
        if (!character::ValidCustomMotionKey(key) || clip < 0)
        {
            throw std::invalid_argument("Invalid custom motion: " + key);
        }
    }
    for (const auto& binding : character::MotionBindings)
    {
        const auto value = desc.motions.*binding.setting;
        if ((value && *value < 0) || (desc.RequiresMotion(binding.id) && !clips.contains(binding.key)))
        {
            throw std::runtime_error(std::string("Missing or invalid motion: ") + binding.key);
        }
    }
    std::set<std::string> ids;
    bool shot = false;
    for (const auto& binding : desc.actions)
    {
        const auto& id = ActionId(binding);
        const auto preset = ActionPreset(binding);
        if (!character::ValidSkillId(id) || !ids.insert(id).second || preset.empty() ||
            (id.starts_with("ToyKit.") && (id != "ToyKit." + preset ||
             std::holds_alternative<PresetActionDesc>(binding))))
        {
            throw std::invalid_argument("Invalid, reserved or duplicate Action: " + id);
        }
        if (const auto* heal = std::get_if<CombatHealDesc>(&binding))
        {
            const auto pool = desc.resources.find(heal->resource);
            const bool resource = heal->resource.empty() ? heal->cost == 0 && heal->cooldown == 0 :
                pool != desc.resources.end() && heal->cost >= 0 && heal->cost <= pool->second.maximum &&
                std::isfinite(heal->cooldown) && heal->cooldown >= 0;
            if ((desc.role != CharacterRole::Player && desc.role != CharacterRole::Companion) ||
                !clips.contains(heal->motion) || !std::isfinite(heal->range) || heal->range <= 0 ||
                !std::isfinite(heal->height) || heal->height < 0 || !resource || !effect::Valid(heal->effects) ||
                !(heal->activation >= 0 && heal->activation < 1))
            {
                throw std::invalid_argument("Invalid combat Heal: " + id);
            }
        }
        if (const auto* area = std::get_if<AreaAttackDesc>(&binding))
        {
            if (!desc.combat || !clips.contains(area->motion) || area->damage <= 0 ||
                !std::isfinite(area->radius) || area->radius <= 0 || !std::isfinite(area->height) ||
                area->height < 0 || !(area->activation >= 0 && area->activation < 1))
            {
                throw std::invalid_argument("Invalid AreaAttack: " + id);
            }
        }
        if (const auto* effect = std::get_if<ApplyEffectDesc>(&binding))
        {
            if (desc.role != CharacterRole::Player || !character::ValidSkillId(effect->effect))
            {
                throw std::invalid_argument("Invalid ApplyEffect: " + id);
            }
        }
        if (const auto* cast = std::get_if<CastDesc>(&binding))
        {
            const auto positiveOrZero = [](float value) { return std::isfinite(value) && value >= 0.f; };
            bool valid = desc.role != CharacterRole::None && character::ValidSkillId(cast->effect) &&
                         std::isfinite(cast->originHeight) && cast->waves >= 0 && cast->waves <= 64 &&
                         positiveOrZero(cast->interval) && (cast->waves <= 1 || cast->interval > 0.f) &&
                         (cast->effect == "ToyKit.Projectile" ? character::ValidId(cast->projectile) && cast->waves > 0 :
                                                               cast->projectile.empty());
            if (const auto* sec = std::get_if<CastSeconds>(&cast->timing))
            {
                valid = valid && cast->waves > 0 && clips.contains(sec->charge) && clips.contains(sec->release) &&
                        positiveOrZero(sec->blend) && positiveOrZero(sec->windup) && positiveOrZero(sec->recovery) &&
                        std::isfinite(sec->windup + cast->interval * (cast->waves - 1) + sec->recovery);
            }
            else
            {
                const auto& motion = std::get<CastMotion>(cast->timing);
                valid = valid && clips.contains(motion.motion) && motion.hitStart >= 0 && motion.hitEnd <= 1 &&
                        motion.hitStart < motion.hitEnd && positiveOrZero(motion.firstShot) &&
                        (cast->waves ? motion.firstShot + cast->interval * (cast->waves - 1) <= 1 : motion.useHitbox);
            }
            if (!valid)
            {
                throw std::invalid_argument("Invalid Cast settings: " + id);
            }
        }
        if (const auto* play = std::get_if<PlayMotionDesc>(&binding))
        {
            const auto* normal = std::get_if<MotionPlayback>(&play->mode);
            const bool valid = normal ?
                std::isfinite(normal->blendIn) && normal->blendIn >= 0 &&
                std::isfinite(normal->blendOut) && normal->blendOut >= 0 :
                desc.combat && (desc.role == CharacterRole::Enemy || desc.role == CharacterRole::Companion);
            if (!valid || !clips.contains(play->motion))
            {
                throw std::invalid_argument("Invalid PlayMotion settings: " + id);
            }
        }
        if (const auto* guard = std::get_if<GuardDesc>(&binding))
        {
            if (desc.role == CharacterRole::None || !guard->ValidSettings() ||
                (!guard->motion.empty() && !clips.contains(guard->motion)))
            {
                throw std::invalid_argument("Invalid Guard settings: " + id);
            }
        }
        if (const auto* dodge = std::get_if<DodgeDesc>(&binding))
        {
            if (desc.role == CharacterRole::None || !dodge->ValidTimingAndDistance() ||
                (!dodge->motion.empty() && !clips.contains(dodge->motion)))
            {
                throw std::invalid_argument("Invalid Dodge settings: " + id);
            }
        }
        if (std::holds_alternative<ProjectileAttackDesc>(binding))
        {
            if (shot)
            {
                throw std::invalid_argument("Only one aim group per character: " + id);
            }
            shot = true;
        }
        const auto* melee = std::get_if<WindowMeleeDesc>(&binding);
        const auto* leap = std::get_if<LeapAttackDesc>(&binding);
        if (melee || leap)
        {
            if (leap && (!std::isfinite(leap->startRange) || leap->startRange <= 0.f || !leap->approach.Valid()))
            {
                throw std::invalid_argument("Invalid LeapAttack settings: " + id);
            }
            if (melee && melee->approach && !melee->approach->Valid())
            {
                throw std::invalid_argument("Invalid melee approach: " + id);
            }
            const auto it = clips.find(leap ? leap->motion : melee->motion);
            if ((desc.role != CharacterRole::Enemy && desc.role != CharacterRole::Companion) ||
                !desc.combat || it == clips.end() || std::ranges::none_of(desc.combat->windows, [&](const auto& window)
                {
                    return window.clip == it->second;
                }))
            {
                throw std::invalid_argument("Missing melee motion or hit windows: " + id);
            }
        }
    }
    for (const auto& action : desc.ActionsOf<SkillDesc>())
    {
        if (!clips.contains(action.type == SkillType::Melee && action.motion.empty() ? "attack" : action.motion))
        {
            throw std::invalid_argument("Missing motion for action: " + action.id);
        }
    }
}

inline void ValidateCharacterBody(const CharacterDesc& desc)
{
    if (!desc.sceneSlots.empty() && desc.role == CharacterRole::None)
    {
        throw std::invalid_argument("Scene slots require a character role");
    }
    ValidateSceneSlots(desc.sceneSlots);
    if (desc.interaction)
    {
        if (desc.role != CharacterRole::NPC || desc.interaction->IsCollect())
        {
            throw std::invalid_argument("Expected Interaction.Activated on NPC");
        }
        desc.interaction->Validate();
    }
    std::set<std::string> names;
    for (const auto& entry : desc.appearance.lights)
    {
        const auto& name = entry.light.name;
        if (name.empty() || name.find('\0') != std::string::npos || !names.insert(name).second)
        {
            throw std::invalid_argument("Character light needs a unique non-empty name: " + name);
        }
        if (!entry.light.IsValid() || entry.bone.find('\0') != std::string::npos)
        {
            throw std::invalid_argument("Invalid character light: " + entry.light.name);
        }
    }
    const auto requirement = CombatRequirementFor(desc.role);
    const auto* role = character::RoleNames[static_cast<int>(desc.role)];
    if (requirement == CombatRequirement::Required && !desc.combat)
    {
        throw std::invalid_argument(std::string(role) + " requires combat");
    }
    if (requirement == CombatRequirement::Forbidden && desc.combat)
    {
        throw std::invalid_argument(std::string(role) + " does not allow combat");
    }
    if (desc.player)
    {
        if (desc.role != CharacterRole::Player)
        {
            throw std::invalid_argument(std::string(role) + " does not allow player settings");
        }
        const auto& control = *desc.player;
        if (!(
            control.orbitDistanceScale >= .1f && control.orbitDistanceScale <= 5.f &&
            control.followDistance >= .1f && control.followDistance <= 100.f &&
            control.followHeight >= 1.f && control.followHeight <= 10.f &&
            control.followTargetDistance >= 0.f && control.followTargetDistance <= 100.f))
        {
            throw std::runtime_error("Invalid player camera settings.");
        }
        if (!(control.breakDistance >= 1.f && control.breakDistance <= 100.f &&
              control.lostGraceSec >= 0.f && control.lostGraceSec <= 5.f))
        {
            throw std::runtime_error("Invalid lock-on distance or grace period.");
        }
    }
    if ((desc.FindAction<RushDesc>() || desc.FindAction<ProjectileAttackDesc>()) &&
        (desc.role != CharacterRole::Enemy && desc.role != CharacterRole::Companion))
    {
        throw std::invalid_argument("Invalid combat action role");
    }
    for (const auto& r : desc.ActionsOf<RushDesc>())
    {
        if (!desc.combat || !(r.speed > 0 && r.duration > 0 && r.stopDistance >= 0 && r.minDistance >= 0 &&
            (r.maxDistance == 0 || r.maxDistance >= r.minDistance) && r.cooldownSec >= 0 &&
            r.knockback.distance >= 0 && r.knockback.duration >= 0) ||
            !std::isfinite(r.speed + r.duration + r.stopDistance + r.minDistance + r.maxDistance +
                           r.cooldownSec + r.knockback.distance + r.knockback.duration))
        {
            throw std::invalid_argument("Invalid rush settings");
        }
    }
    for (const auto& p : desc.ActionsOf<ProjectileAttackDesc>())
    {
        if (!character::ValidId(p.projectile) || !desc.motions.projectileAttack ||
            (p.airborne && !desc.flight) || p.count < 1 || p.count > 256 ||
            !(p.firstShot >= 0 && p.interval >= 0 && p.firstShot + (p.count - 1) * p.interval < 1 &&
              p.height >= 0 && p.minDistance >= 0 && p.duration > 0 && p.cooldownSec.value_or(0) >= 0) ||
            !std::isfinite(p.height + p.minDistance + p.duration + p.cooldownSec.value_or(0)))
        {
            throw std::invalid_argument("Invalid projectile attack settings or motion");
        }
    }
    if (desc.flight)
    {
        const auto& f = *desc.flight;
        if ((desc.role != CharacterRole::Enemy && desc.role != CharacterRole::Companion) ||
            !(f.height > 0 && f.riseSpeed > 0 && f.fallSpeed > 0) ||
            !std::isfinite(f.height + f.riseSpeed + f.fallSpeed))
        {
            throw std::invalid_argument("Invalid flight settings or role");
        }
    }
    ValidateMotionAssignments(desc, character::ResolveMotionClips(desc));
    const auto range = [](const char* field, float value, float low, float high) {
        if (!(value >= low && value <= high))
        {
            throw std::runtime_error(std::string("Invalid character field: ") + field);
        }
    };
    if (!std::isfinite(desc.turnSpeedDegPerSec) || desc.turnSpeedDegPerSec < 0.f ||
        (!desc.UsesAgentMovement() && desc.turnSpeedDegPerSec != DefaultTurnSpeedDegPerSec))
    {
        throw std::invalid_argument("Invalid turnSpeedDegPerSec");
    }
    range("scale", desc.scale, .1f, 6.f);
    range("yaw", desc.yaw, -180.f, 180.f);
    range("vision.fov", desc.vision.fov, 1.f, 180.f);
    range("vision.distance", desc.vision.distance, 1.f, 50.f);
    range("vision.nearDistance", desc.vision.nearDistance, 0.f, 50.f);
    const auto& look = desc.appearance;
    ValidateCharacterAsset(desc.model);
    ValidateCharacterAsset(desc.footstepSound);
    range("appearance.nameHeight", look.nameHeight, -5.f, 30.f);
    for (float component : look.invulnerableGlowColor)
    {
        range("appearance.invulnerableGlowColor", component, 0.f, 1.f);
    }
    ValidateCollider(desc.body);
    std::set<std::string> ids;
    auto validatePart = [&](const auto& part)
    {
        if (part.id.empty() || !ids.insert(part.id).second)
        {
            throw std::runtime_error("Missing or duplicate collider ID: " + part.id);
        }
        ValidateCollider(part.box, !part.bone.empty());
    };
    if (desc.hurtboxes.empty())
    {
        throw std::runtime_error("Missing character hurtbox");
    }
    for (const auto& part : desc.hurtboxes)
    {
        validatePart(part);
        if (!(part.damageMultiplier >= 0.f && std::isfinite(part.damageMultiplier)))
        {
            throw std::runtime_error("Invalid damage multiplier: " + part.id);
        }
    }
    if (desc.combat)
    {
        if (desc.combat->hitboxes.empty())
        {
            throw std::runtime_error("Missing melee hitbox");
        }
        std::set<std::string> attacks;
        for (const auto& part : desc.combat->hitboxes)
        {
            validatePart(part);
            attacks.insert(part.id);
        }
        std::map<int, float> ends;
        for (const auto& window : desc.combat->windows)
        {
            if (window.clip < 0 || window.hitboxes.empty() ||
                !(window.start >= ends[window.clip] && window.start < window.end && window.end <= 1.f))
            {
                throw std::runtime_error("Invalid or unordered hit window");
            }
            ends[window.clip] = window.end;
            std::set<std::string> selected;
            for (const auto& id : window.hitboxes)
            {
                if (!attacks.contains(id) || !selected.insert(id).second)
                {
                    throw std::runtime_error("Unknown or duplicate hitbox: " + id);
                }
            }
        }
        const auto& kb = desc.combat->knockback;
        if (!(kb.distance >= 0.f && kb.distance <= 20.f && kb.duration >= .01f && kb.duration <= 5.f))
        {
            throw std::runtime_error("Invalid knockback distance or duration.");
        }
    }
}

} // namespace toy::kit::detail
