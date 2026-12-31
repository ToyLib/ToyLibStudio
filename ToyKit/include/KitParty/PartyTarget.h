#pragma once

#include "KitCharacter/Character.h"
#include <span>
#include <string>
#include <string_view>

namespace toy::kit::party
{
inline std::string TargetKey(const TargetHandle& handle)
{
    return std::to_string(handle.InstanceId());
}

// メニューを開いた後に再生成された同種の仲間を選択しない。
inline Character* FindTarget(std::span<const TargetHandle> members, std::string_view key)
{
    for (const auto& handle : members)
    {
        if (TargetKey(handle) == key)
        {
            return dynamic_cast<Character*>(handle.Resolve());
        }
    }
    return nullptr;
}

inline Character* FindByDefinition(std::span<const TargetHandle> members, std::string_view id)
{
    for (const auto& handle : members)
    {
        auto* member = dynamic_cast<Character*>(handle.Resolve());
        if (member && member->DefinitionId() == id)
        {
            return member;
        }
    }
    return nullptr;
}
}
