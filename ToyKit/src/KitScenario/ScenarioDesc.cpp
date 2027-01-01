#include "KitScenario/ScenarioDesc.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "KitEvent/EventBus.h"
#include <cmath>
#include <stdexcept>

namespace toy::kit {

std::string ScenarioLine::Message() const
{
    return speaker.empty() ? text : speaker + "「" + text + "」";
}

void ScenarioDesc::Validate() const
{
    if (eventID.empty() || start.empty() || !lines.contains(start))
    {
        throw std::runtime_error("Invalid scenario eventID or start: " + eventID + " / " + start);
    }
    for (const auto& [id, line] : lines)
    {
        const size_t count = line.choices.empty() ? 1 : line.choices.size();
        if (id.empty() || line.text.empty() || line.routes.size() != count || line.defaultChoice < 0
            || static_cast<size_t>(line.defaultChoice) >= count)
        {
            throw std::runtime_error("Invalid scenario line or choices: " + id);
        }
        for (const auto& choice : line.choices)
        {
            if (choice.empty())
            {
                throw std::runtime_error("Empty choice: " + id);
            }
        }
        if (!std::isfinite(line.environmentDuration) || line.environmentDuration < 0.f ||
            (!line.environment && line.environmentDuration != 0.f))
        {
            throw std::runtime_error("Invalid environment duration");
        }
        if (line.environment && !DefinitionPaths::ValidId(*line.environment))
        {
            throw std::runtime_error("Invalid environment ID: " + *line.environment);
        }
        if (line.camera)
        {
            const auto& camera = *line.camera;
            if (camera.position.empty() || camera.actor.empty() || !std::isfinite(camera.duration) || camera.duration < 0)
            {
                throw std::runtime_error("Invalid scenario camera: " + id);
            }
            for (float offset : camera.offset)
            {
                if (!std::isfinite(offset))
                {
                    throw std::runtime_error("Invalid camera offset: " + id);
                }
            }
        }
        for (const auto& route : line.routes)
        {
            if (route.emission)
            {
                const auto& emission = *route.emission;
                if (!EventDesc::ValidName(emission.event))
                {
                    throw std::runtime_error("Invalid scenario event: " + emission.event);
                }
                if (emission.scope)
                {
                    EventRegistry::ValidateAddress(Event{.name=emission.event,.scope=*emission.scope});
                }
            }
            if (!route.next.empty() && route.emission)
            {
                throw std::runtime_error("A scenario route cannot have both next and event");
            }
            if (!route.next.empty() && !lines.contains(route.next))
            {
                throw std::runtime_error("Unknown scenario destination: " + id + " -> " + route.next);
            }
        }
    }
}

} // namespace toy::kit
