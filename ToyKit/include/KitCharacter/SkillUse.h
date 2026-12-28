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
// メニューからの回復魔法の使用可否を、リソースを消費せずに判定する。
SkillUseResult CanUseFromMenu(const runtime::CharacterRuntime& player, const std::string& id, const Character& target);
// 確定時に再判定し、効果の適用に成功した場合だけコストとクールダウンを反映する。
SkillUseReport UseFromMenu(runtime::CharacterRuntime& player, const std::string& id, Character& target);
}
} // namespace toy::kit
