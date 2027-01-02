#include "KitEvent/EventRegistry.h"
#include "KitEvent/StandardEvents.h"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace toy::kit {
EventRegistry::EventRegistry()
{
    for (const auto& desc : StandardEvents())
    {
        desc.Validate();
        if (!definitions.emplace(desc.name, desc).second)
        {
            throw std::logic_error("Duplicate standard event: " + desc.name);
        }
    }
}

void EventRegistry::RegisterProgressKey(const std::string& key, const std::string& label,
                                        const std::vector<ProgressUpdate>& updates)
{
    if (key.empty() || key.find_first_of(" \t\r\n") != std::string::npos ||
        label.find_first_not_of(" \t\r\n") == std::string::npos)
    {
        throw std::invalid_argument("Invalid progress key or label: " + key);
    }
    for (auto it = updates.begin(); it != updates.end(); ++it)
    {
        it->when.Validate(this);
        if (it->when.count != 1 || (it->operation != ProgressUpdate::Operation::Add &&
            it->operation != ProgressUpdate::Operation::Set))
        {
            throw std::invalid_argument("Invalid progress update: " + key);
        }
        if (std::any_of(updates.begin(), it, [&](const auto& other)
        {
            return other.when == it->when;
        }))
        {
            throw std::invalid_argument("Duplicate progress update: " + key + " / " + it->when.event);
        }
    }
    if (!mProgressKeys.emplace(key, label).second)
    {
        throw std::invalid_argument("Duplicate progress key: " + key);
    }
    if (!updates.empty())
    {
        mProgressUpdates.emplace(key, updates);
    }
}

void EventRegistry::Register(EventDesc definition)
{
    definition.Validate();
    static constexpr std::string_view reserved[] = {
        "Game", "Scene", "Phase", "Character", "Attack", "Combat", "Status", "Item", "Interaction", "Scenario", "Timer", "UI"
    };
    const auto& name = definition.name;
    const auto category = std::string_view(name).substr(0, name.find('.'));
    if (std::ranges::find(reserved, category) != std::end(reserved))
    {
        throw std::invalid_argument("Reserved event category: " + name);
    }
    if (!definitions.try_emplace(name, std::move(definition)).second)
    {
        throw std::invalid_argument("Duplicate event: " + name);
    }
}

const EventDesc* EventRegistry::Find(std::string_view name) const
{
    const auto it = definitions.find(name);
    return it == definitions.end() ? nullptr : &it->second;
}

const EventDesc& EventRegistry::Get(std::string_view name) const
{
    if (const auto* desc = Find(name))
    {
        return *desc;
    }
    throw std::invalid_argument("Unknown event: " + std::string(name));
}

Event EventRegistry::Make(std::string_view name, EventPayload payload) const
{
    const auto& desc = Get(name);
    desc.ValidatePayload(payload);
    return {.name = desc.name, .scope = desc.defaultScope, .payload = std::move(payload)};
}

Event EventRegistry::Make(EventEmissionDesc emission, EventSource source, std::uint64_t targetId) const
{
    auto event = Make(emission.event,std::move(emission.payload));
    if (emission.scope)
    {
        event.scope = *emission.scope;
    }
    event.source = std::move(source);
    event.targetId = targetId;
    ValidateAddress(event);
    return event;
}

void EventRegistry::Validate(const Event& event) const
{
    Get(event.name).ValidatePayload(event.payload);
    ValidateAddress(event);
}

void EventRegistry::ValidateAddress(const Event& event)
{
    if (event.scope < EventScope::Game || event.scope > EventScope::Broadcast)
    {
        throw std::invalid_argument(event.name + ": invalid scope");
    }
    if ((event.scope == EventScope::Target) != (event.targetId != 0))
    {
        throw std::invalid_argument(event.name + ": targetId required only for Target");
    }
    if (event.scope == EventScope::Self && !event.source.instanceId)
    {
        throw std::invalid_argument(event.name + ": Self requires a sender instance");
    }
}
} // namespace toy::kit
