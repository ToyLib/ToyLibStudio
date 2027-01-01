#include "KitCharacter/Behavior/StateGraph.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "KitEvent/EventDesc.h"
#include <set>
#include <stdexcept>

namespace toy::kit::runtime {
void ValidateStructure(const StateGraph& d)
{
    const auto& t = d.agent.targeting;
    if (!(t.switchCooldownSec >= 0 && t.switchCooldownSec <= 10) ||
        !(d.agent.detectionDistance >= 1 && d.agent.detectionDistance <= 100) ||
        (t.policy != TargetPolicy::Nearest && t.policy != TargetPolicy::LowestHp))
    {
        throw std::invalid_argument("Agent の検知距離は 1〜100 m、切替間隔は 0〜10 秒で指定してください。");
    }
    if (!DefinitionPaths::ValidId(d.id))
    {
        throw std::invalid_argument("Invalid definition ID: " + d.id);
    }
    std::set<std::string> ids;
    for (const auto& row : d.states)
    {
        if (!DefinitionPaths::ValidId(row.id) || !ids.insert(row.id).second)
        {
            throw std::invalid_argument("Invalid or duplicate state: " + row.id);
        }
    }
    if (!ids.contains(d.initial))
    {
        throw std::invalid_argument("Unknown initial state: " + d.initial);
    }
    for (const auto& r : d.transitions)
    {
        if (r.IsEvent() ? !EventDesc::ValidName(r.name) : r.name.empty() || r.name.find(':') != std::string::npos)
        {
            throw std::invalid_argument("Invalid transition trigger: " + r.name);
        }
        if ((r.from != "*" && !ids.contains(r.from)) ||
            (r.operation == Operation::Pop ? !r.to.empty() : !ids.contains(r.to) || r.to == r.from))
        {
            throw std::invalid_argument("Invalid transition " + r.from + " -> " + r.to);
        }
    }
}

} // namespace toy::kit::runtime
