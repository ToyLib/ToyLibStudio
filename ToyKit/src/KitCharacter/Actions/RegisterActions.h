#pragma once
#include "KitCharacter/Module/CharacterRegistry.h"

namespace toy::kit::runtime {

void RegisterAimActions(CharacterRegistry& registry, const ProjectileAttackDesc& attack);
CharacterRegistry::Resident BindAimActions(CharacterRegistry& registry, Application& app, Character& body,
                                          const CharacterDesc& data, const CharacterRegistry::ActionUsers& users);
void RegisterCommonActions(CharacterRegistry& registry, const CharacterDesc& data);
void RegisterPlayerActions(CharacterRegistry& registry, const CharacterDesc& data);
void RegisterCombatActions(CharacterRegistry& registry, const CharacterDesc& data);

} // namespace toy::kit::runtime
