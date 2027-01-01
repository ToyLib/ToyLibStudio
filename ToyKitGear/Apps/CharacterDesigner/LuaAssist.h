#pragma once
#include "KitCharacter/Behavior/LuaActions.h"
#include "GearUI/LuaSource.h"
#include "KitCharacter/Behavior/CharacterBehavior.h"

namespace character_designer {
inline std::string_view ActionArguments(const toy::kit::runtime::ActionSpec& spec)
{
    if (spec.argument == toy::kit::runtime::ActionArgument::MoveToTarget)
    {
        return ", {speed=2, stopDistance=1, timeout=10}";
    }
    if (spec.argument == toy::kit::runtime::ActionArgument::Orbit)
    {
        return ", {duration=1, speed=2, side=1, radius=0, reverse=true}";
    }
    if (spec.argument == toy::kit::runtime::ActionArgument::Wait)
    {
        return ", {duration=1}";
    }
    if (spec.argument == toy::kit::runtime::ActionArgument::Dodge)
    {
        return ", {x=1, z=0}";
    }
    if (spec.argument == toy::kit::runtime::ActionArgument::MoveTo)
    {
        return ", {x=2, z=0, speed=2, stopDistance=0.2, timeout=10}";
    }
    if (spec.requiresInput)
    {
        return ", input";
    }
    if (spec.preset == "RunToTarget")
    {
        return ", {speed=8, stopDistance=2}";
    }
    if (spec.preset == "AdjustDistance")
    {
        return ", {speed=2, stopDistance=2}";
    }
    if (spec.preset == "Strafe")
    {
        return ", {x=1}";
    }
    if (spec.preset == "FollowLeader")
    {
        return ", {stopDistance=2}";
    }
    if (spec.walkOffset)
    {
        return ", {x=2, z=0, speed=2}";
    }
    if (spec.argument == toy::kit::runtime::ActionArgument::Motion)
    {
        return R"(, {name="idle", blendIn=0.1, loop=false})";
    }
    if (spec.argument == toy::kit::runtime::ActionArgument::Light)
    {
        return R"(, {name="LightName", enabled=true})";
    }
    return {};
}

using toy::kit::ActionLiteral;
using toy::kit::ActionUsage;
using toy::kit::ScanActions;

inline std::string CompleteAction(const ActionLiteral& literal, std::string_view text, const toy::kit::runtime::ActionSpec& spec)
{
    const auto& [begin, end, line, closed] = literal;
    std::string result = spec.id;
    result += text[begin - 1];
    const auto pos = text.find_first_not_of(" \t", end + size_t(closed));
    const bool unfinished = pos == text.npos || text[pos] == '\n';
    if (unfinished || text[pos] == ')')
    {
        result += ActionArguments(spec);
    }
    if (unfinished)
    {
        result += ")";
    }
    return result;
}

inline std::vector<ActionLiteral> ActionLiterals(std::string_view text, const toy::kit::gear::LuaSource& source)
{
    return ScanActions(text, source).literals;
}
}
