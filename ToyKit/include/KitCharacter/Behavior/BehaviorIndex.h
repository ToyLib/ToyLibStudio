#pragma once
#include "KitCharacter/Behavior/BehaviorProject.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitEvent/EventDocument.h"

namespace toy::kit::runtime {
void ValidateBehaviorDraft(const CharacterRegistry& registry, const EventRegistry& events,
                           const CharacterDesc& actor, const StateGraph& graph);

struct BehaviorIndex
{
    toy::kit::CharacterStatusRules status;
    std::map<std::string, StateGraph> definitions;
    std::set<std::string> nativeOnly;
    std::map<std::string, std::string> assignments;
    std::map<std::string, StateGraph> personal;
    const std::string& Id(const CharacterDesc& c) const
    {
        const auto it = assignments.find(c.id);
        return it == assignments.end() ? c.stateGraph : it->second;
    }
    const StateGraph& Effective(const CharacterDesc& c) const
    {
        const auto it = personal.find(c.id);
        if (it != personal.end() && it->second.id == Id(c))
        {
            return it->second;
        }
        return definitions.at(Id(c));
    }
    std::vector<toy::kit::SlotSource> slotSources;
    std::map<std::string, CharacterDesc> characters;
    std::map<std::string, std::vector<std::string>> users;
    std::vector<std::string> issues;
    void Refresh(const DefinitionPaths& paths, const EventRegistry& events);
    void Validate(const DefinitionPaths& paths, const EventRegistry& events, const CharacterDesc& c, const StateGraph& d) const;
    void Save(const DefinitionPaths& paths, const EventRegistry& events, const StateGraph& d, bool overwrite);
};

}
