#pragma once
#include "KitCharacter/NPCRegistry.h"

namespace toy::kit::character {
void RegisterFighterStates(CharacterStateRegistry& registry);
void ConfigureFighter(AgentStateBuilder& builder, const CharacterData& c, Prefab* target, EnemyTargeting targeting);
std::unique_ptr<IBehavior> MakeFollowLeaderBehavior(const CharacterData& c);
}
