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
    if (staging)
    {
        const auto& stage = *staging;
        const auto& shot = stage.shot;
        const auto require = [&](bool valid)
        {
            if (!valid)
            {
                throw std::runtime_error("Invalid dialogue staging: " + eventID);
            }
        };
        const auto positive = [](float value)
        {
            return std::isfinite(value) && value > 0.f;
        };
        const auto nonNegative = [&](float value)
        {
            return positive(value) || value == 0.f;
        };
        const auto checkColor = [&](const auto& color)
        {
            for (float channel : color)
            {
                require(nonNegative(channel) && channel <= 1.f);
            }
        };
        require(std::isfinite(shot.sideDistance) && shot.sideDistance != 0.f &&
                std::isfinite(shot.towardFirst) && std::isfinite(shot.eyeHeight) &&
                std::isfinite(shot.targetHeight) && nonNegative(shot.duration));
        for (const auto& offset : {stage.firstXZ, stage.secondXZ})
        {
            require(!offset || (std::isfinite((*offset)[0]) && std::isfinite((*offset)[1])));
        }
        require(!stage.firstXZ || stage.firstXZ != stage.secondXZ);
        require(!stage.secondScale || positive(*stage.secondScale));
        if (stage.light)
        {
            checkColor(stage.light->color);
            require(nonNegative(stage.light->intensity));
        }
        if (stage.sound)
        {
            require(stage.sound->path.empty() || DefinitionPaths::ValidSEPath(stage.sound->path));
            require(nonNegative(stage.sound->volume) && stage.sound->volume <= 1.f);
        }
        if (stage.particles)
        {
            const auto& particles = *stage.particles;
            require(std::isfinite(particles.height));
            for (const auto* id : {&particles.intro, &particles.start, &particles.end})
            {
                require(id->empty() || DefinitionPaths::ValidId(*id));
            }
        }
        if (stage.message)
        {
            require(nonNegative(stage.message->seconds));
        }
        if (stage.returnView)
        {
            const auto& view = *stage.returnView;
            require(!view.eye.empty() && !view.target.empty() && view.eye != view.target);
        }
        if (stage.motion)
        {
            require(nonNegative(stage.motion->delay) && positive(stage.motion->duration));
        }
        if (stage.glow)
        {
            const auto& glow = *stage.glow;
            for (const auto& color : glow.colors)
            {
                checkColor(color);
            }
            require(nonNegative(glow.pulseSpeed) && nonNegative(glow.spacing) && std::isfinite(glow.height) &&
                    std::isfinite(glow.rise) && nonNegative(glow.stagger) && positive(glow.seconds) &&
                    nonNegative(glow.beamDelay) && nonNegative(glow.intensity) && nonNegative(glow.pulseIntensity));
        }
    }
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
