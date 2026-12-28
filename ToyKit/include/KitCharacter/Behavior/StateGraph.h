#pragma once

#include "KitCharacter/Behavior/BehaviorData.h"

namespace toy::kit::runtime {

enum class Operation { Change, Push, Pop, Reset };
enum class TransitionTrigger { Condition, Event };

struct StateGraph
{
    bool operator==(const StateGraph&) const = default;
    struct TransitionRule
    {
        bool operator==(const TransitionRule&) const = default;
        std::string from, to, name;
        Operation operation{Operation::Change};
        TransitionTrigger trigger{TransitionTrigger::Condition};
        bool IsEvent() const { return trigger == TransitionTrigger::Event; }
    };
    std::string id, initial;
    std::vector<character::StateDefinition> states;
    std::vector<TransitionRule> transitions;
    character::AgentSettings agent{};
};

void ValidateStructure(const StateGraph& definition);

} // namespace toy::kit::runtime
