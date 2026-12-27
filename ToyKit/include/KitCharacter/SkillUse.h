#pragma once
#include <string>

namespace toy::kit {
namespace runtime { class CharacterRuntime; }

enum class SkillUseResult
{
    Success, NotLearned, NotUsableFromMenu, InvalidTarget, InsufficientResource, CoolingDown, Busy, NoEffect
};
struct SkillUseReport { SkillUseResult result; int healed = 0; };

namespace skill_use {
SkillUseResult CanUseFromMenu(const runtime::CharacterRuntime& player, const std::string& id);
SkillUseReport UseFromMenu(runtime::CharacterRuntime& player, const std::string& id);
}
} // namespace toy::kit
