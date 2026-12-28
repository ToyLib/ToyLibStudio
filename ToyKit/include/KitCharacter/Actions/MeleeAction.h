#pragma once
#include "KitCharacter/Actions/AttackAction.h"
#include <map>

namespace toy::kit::runtime {

// 発光の残り時間は攻撃終了後も PlayerSkills が管理する。
ActionSpec MakePlayerMeleeAction(const CharacterDesc& data, const SkillDesc& skill, Character& body,
                                 std::map<std::string, Cooldown>& lights,
                                 std::function<void(const SkillSound&)> sound);

} // namespace toy::kit::runtime
