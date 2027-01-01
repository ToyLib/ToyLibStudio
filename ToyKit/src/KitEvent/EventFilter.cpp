#include "KitEvent/SceneSlotDesc.h"
#include "KitCore/Project/DefinitionPaths.h"
#include <algorithm>
#include <stdexcept>

namespace toy::kit {
void SceneSlotDesc::Validate(const EventRegistry* registry) const
{
    when.Validate(registry);
    auto id = source.id;
    if (source.kind == SourceKind::Definition && id.starts_with("Object/"))
    {
        id.erase(0, 7);
    }
    const bool named = source.kind == SourceKind::Definition || source.kind == SourceKind::Placement;
    if (source.kind > SourceKind::Placement || source.kind < SourceKind::All ||
        (named ? !DefinitionPaths::ValidId(id) : !id.empty()))
    {
        throw std::invalid_argument("Invalid scene slot source: " + source.id);
    }
    static const EventRegistry standard;
    const auto* desc = (registry ? *registry : standard).Find(when.event);
    if (desc && desc->defaultScope != EventScope::Scene)
    {
        throw std::invalid_argument("Expected Scene scope: " + when.event);
    }
}

bool SceneSlotDesc::Accepts(const EventSource& emitter, std::uint64_t owner) const
{
    switch (source.kind)
    {
        case SourceKind::All: return true;
        case SourceKind::Self: return owner && emitter.instanceId == owner;
        case SourceKind::Definition: return emitter.definitionId == source.id;
        case SourceKind::Placement: return emitter.placementId == source.id;
    }
    return false;
}

void ValidateSceneSlots(const std::vector<SceneSlotDesc>& slots, const EventRegistry* registry)
{
    for (auto it = slots.begin(); it != slots.end(); ++it)
    {
        it->Validate(registry);
        if (std::find(slots.begin(), it, *it) != it)
        {
            throw std::invalid_argument("Duplicate scene slot: " + it->when.event);
        }
    }
}

void EventFilter::Validate(const EventRegistry* registry) const
{
    if (count < 1 || !EventDesc::ValidName(event))
    {
        throw std::invalid_argument("Invalid event or count: " + event);
    }
    if (registry)
    {
        registry->Get(event).ValidateConditions(filter);
    }
    else
    {
        // 保存時も標準定義を検証する。ゲーム固有の定義は開始時に照合する。
        static const EventRegistry standard;
        if (const auto* desc = standard.Find(event))
        {
            desc->ValidateConditions(filter);
        }
    }
}

bool EventFilter::Matches(const Event& value) const
{
    if (event != value.name)
    {
        return false;
    }
    for (const auto& [key, expected] : filter)
    {
        auto it = value.payload.find(key);
        if (it == value.payload.end() || it->second != expected)
        {
            return false;
        }
    }
    return true;
}

bool EventFilter::Advance(const Event& value, int& hits) const
{
    if (!Matches(value) || ++hits < count)
    {
        return false;
    }
    hits = 0;
    return true;
}
}
