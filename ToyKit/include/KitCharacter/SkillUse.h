#pragma once
#include <string>

namespace toy::kit {
class Character;
namespace runtime { class CharacterRuntime; }

enum class SkillUseResult
{
    Success, NotLearned, NotUsableFromMenu, InvalidTarget, InsufficientResource, CoolingDown, Busy, NoEffect
};
struct SkillUseReport { SkillUseResult result; int healed = 0; };

namespace skill_use {
SkillUseResult CanUseFromMenu(const runtime::CharacterRuntime& player, const std::string& id, const Character& target);
SkillUseReport UseFromMenu(runtime::CharacterRuntime& player, const std::string& id, Character& target);
}
} // namespace toy::kit
