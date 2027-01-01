#pragma once
#include "Project.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "ParametersPanel.h"
#include "KitCharacter/Module/CharacterRegistry.h"

namespace character_designer::parameters
{

void Health(toy::IntParameters& p);

void Sound(const char* label, toy::kit::SkillSound& sound);

void ProjectileId(std::string& projectile, const toy::kit::DefinitionPaths& paths);

void CombatActions(CharacterDesc& c, const toy::kit::DefinitionPaths& paths,
                   const toy::kit::runtime::CharacterRegistry::ActionUsers& users = {});

void Skill(toy::kit::SkillDesc& a, const CharacterDesc& c, const toy::kit::DefinitionPaths& paths);

struct SkillPanel
{
    std::string resource, action;
    int type{};
    std::string bindingId, preset, windowMotion;

    static void SelectMotion(std::string& motion, const std::vector<std::string>& choices);

    static void EditActionMotion(std::string& motion, const CharacterDesc& c);

    static void EditDodge(toy::kit::DodgeDesc& dodge, const CharacterDesc& c);

    static void EditCast(toy::kit::CastDesc& cast, const CharacterDesc& c,
                         const toy::kit::runtime::CharacterRegistry& registry, const toy::kit::DefinitionPaths& paths);

    static void EditApproach(toy::kit::MeleeApproach& step);

    void Bindings(CharacterDesc& c, const toy::kit::DefinitionPaths& paths, const toy::kit::runtime::CharacterRegistry& registry,
                  const toy::kit::runtime::CharacterRegistry::ActionUsers& users);

    void Draw(CharacterDesc& c, const toy::kit::runtime::CharacterRegistry& registry,
              const toy::kit::DefinitionPaths& paths);
};
} // namespace character_designer::parameters
