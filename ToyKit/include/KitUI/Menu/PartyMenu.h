#pragma once

#include "KitCharacter/Skills/SkillUse.h"
#include "KitGameplay/Item/ItemUse.h"
#include "KitGameplay/Party/PartyTarget.h"
#include "KitUI/Menu/Menu.h"
#include "KitCharacter/Actions/Combat/AttackAction.h"
#include <sstream>

namespace toy::kit::menu
{
inline bool CanUseItem(const Inventory& bag, const std::string& id, std::span<const TargetHandle> members)
{
    for (const auto& handle : members)
    {
        auto* target = dynamic_cast<Character*>(handle.Resolve());
        if (target && item_use::CanUse(bag, id, *target) == ItemUseResult::Success)
        {
            return true;
        }
    }
    return false;
}

inline SkillUseResult CheckSkill(const runtime::CharacterRuntime& player, const std::string& id,
                                 std::span<const TargetHandle> members)
{
    auto result = SkillUseResult::InvalidTarget;
    for (const auto& handle : members)
    {
        if (auto* target = dynamic_cast<Character*>(handle.Resolve()))
        {
            result = skill_use::CanUseFromMenu(player, id, *target);
            if (result != SkillUseResult::NoEffect && result != SkillUseResult::InvalidTarget)
            {
                break;
            }
        }
    }
    return result;
}

// 名前と使用不可の理由はゲーム側の言語・ルールに従う。
template<class Name, class Reason>
MenuContent PartyTargets(std::span<const TargetHandle> members, std::string label, Name name, Reason reason)
{
    MenuContent content;
    content.status = std::move(label);
    for (const auto& handle : members)
    {
        auto* target = dynamic_cast<Character*>(handle.Resolve());
        if (!target)
        {
            continue;
        }
        const auto hp = target->GetStatus();
        auto value = hp ? "HP " + std::to_string(hp->hp) + " / " + std::to_string(hp->maxHp) : "—";
        if (auto mp = target->Resource("MP").lock())
        {
            std::ostringstream text;
            text << "  MP " << mp->pool.Value() << " / " << mp->pool.Max();
            value += text.str();
        }
        const std::string message = reason(*target);
        content.entries.push_back({party::TargetKey(handle), name(*target), value, {}, {}, message.empty(), message});
    }
    return content;
}
}
