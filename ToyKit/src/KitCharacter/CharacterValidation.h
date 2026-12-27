#pragma once

#include "KitCharacter/CharacterFile.h"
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

inline void ValidateCollider(const Collider& box)
{
    for (size_t i = 0; i < box.offset.size(); ++i)
    {
        if (!(box.offset[i] >= -20.f && box.offset[i] <= 20.f &&
              box.scale[i] >= .01f && box.scale[i] <= 10.f))
        {
            throw std::runtime_error("Invalid character collider offset or scale.");
        }
    }
}

inline void ValidateCharacterBody(const CharacterDesc& desc)
{
    if (!desc.sceneSlots.empty() && desc.role == CharacterRole::None)
        throw std::invalid_argument("Scene slots require a character role");
    ValidateSceneSlots(desc.sceneSlots);
    for (const auto& slot : desc.sceneSlots)
        if (!slot.sourceId.empty() && !character::ValidId(slot.sourceId))
            throw std::invalid_argument("Invalid scene slot source: " + slot.sourceId);
    if (desc.interaction)
    {
        if (desc.role != CharacterRole::NPC || desc.interaction->IsCollect())
            throw std::invalid_argument("Expected Interaction.Activated on NPC");
        desc.interaction->Validate();
    }
    std::set<std::string> names;
    for (const auto& entry : desc.appearance.lights)
    {
        const auto& name = entry.light.name;
        if (name.empty() || name.find('\0') != std::string::npos || !names.insert(name).second)
            throw std::invalid_argument("Character light needs a unique non-empty name: " + name);
        if (!entry.light.IsValid() || entry.bone.find('\0') != std::string::npos)
            throw std::invalid_argument("Invalid character light: " + entry.light.name);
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
        if (!(control.breakDistance >= 1.f && control.breakDistance <= 100.f &&
              control.lostGraceSec >= 0.f && control.lostGraceSec <= 5.f))
        {
            throw std::runtime_error("Invalid lock-on distance or grace period.");
        }
        for (const auto& binding : character::PlayerMotionBindings)
        {
            if (const auto clip = control.motions.*binding.setting; clip && *clip < 0)
            {
                throw std::runtime_error("Invalid player motion clip.");
            }
        }
    }
    for (const auto& [key, clip] : desc.motions.custom)
    {
        if (!character::ValidCustomMotionKey(key) || clip < 0)
            throw std::invalid_argument("Invalid custom motion: " + key);
    }
    for (const auto& binding : character::MotionBindings)
    {
        if (desc.motions.*binding.member < 0)
        {
            throw std::runtime_error(std::string("Invalid motion clip: ") + binding.key);
        }
    }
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
    ValidateCharacterAsset(look.font);
    ValidateCharacterAsset(look.candidateTexture);
    ValidateCharacterAsset(look.lockedTexture);
    range("appearance.fontSize", look.fontSize, 1, 256);
    range("appearance.nameHeight", look.nameHeight, -5.f, 30.f);
    range("appearance.nameMaxDistance", look.nameMaxDistance, 0.f, 1000.f);
    range("appearance.nameFadeDistance", look.nameFadeDistance, 0.f, 1000.f);
    range("appearance.contour", look.contour, .9f, 1.2f);
    for (float component : look.invulnerableGlowColor)
    {
        range("appearance.invulnerableGlowColor", component, 0.f, 1.f);
    }
    for (float component : look.nameColor)
    {
        range("appearance.nameColor", component, 0.f, 1.f);
    }
    ValidateCollider(desc.body);
    if (desc.combat)
    {
        ValidateCollider(desc.combat->attack);
        const auto& kb = desc.combat->knockback;
        if (!(kb.distance >= 0.f && kb.distance <= 20.f && kb.duration >= .01f && kb.duration <= 5.f))
        {
            throw std::runtime_error("Invalid knockback distance or duration.");
        }
    }
}

} // namespace toy::kit::detail
