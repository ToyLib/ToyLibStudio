#include "FlowLoading.h"
#include "KitCore/Project/DefinitionPaths.h"
#include <cmath>
#include <algorithm>
#include <stdexcept>

namespace toy::kit {
bool FlowDocument::CanAddScene(const std::string& id) const
{
    return DefinitionPaths::ValidId(id) && !scenes.contains(id);
}

void FlowDocument::AddScene(const std::string& id, float x, float y)
{
    if (!CanAddScene(id) || !std::isfinite(x) || !std::isfinite(y))
    {
        throw std::runtime_error("Invalid or duplicate scene: " + id);
    }
    scenes.emplace(id, Node{x, y, {}});
    if (initial.empty())
    {
        initial = id;
    }
}

void FlowDocument::RemoveScene(std::string id)
{
    if (!scenes.erase(id))
    {
        return;
    }
    for (auto& [name, node] : scenes)
    {
        std::erase_if(node.routes, [&](const auto& route) { return route.target == id; });
    }
    if (initial == id)
    {
        initial.clear();
    }
}

namespace {
template<class Scenes>
void ValidateFlow(const std::string& initial, const Scenes& scenes, const EventRegistry* registry)
{
    if (!scenes.count(initial))
    {
        throw std::runtime_error("Select an initial scene.");
    }
    for (const auto& [id, node] : scenes)
    {
        if (!DefinitionPaths::ValidId(id))
        {
            throw std::runtime_error("Invalid scene: " + id);
        }
        std::vector<EventFilter> seen;
        for (const auto& route : node.routes)
        {
            route.when.Validate(registry);
            if (std::ranges::find(seen, route.when) != seen.end())
            {
                throw std::runtime_error(id + ": duplicate condition " + route.when.event);
            }
            seen.push_back(route.when);
            if (!scenes.count(route.target))
            {
                throw std::runtime_error(id + ": choose a destination for " + route.when.event);
            }
        }
    }
}

} // namespace

void FlowDefinition::Validate(const EventRegistry* registry) const
{
    ValidateFlow(initial,scenes,registry);
}

FlowDefinition FlowDocument::Build() const
{
    return detail::BuildFlow(*this, nullptr);
}

FlowDefinition detail::BuildFlow(const FlowDocument& document, const EventRegistry* registry)
{
    document.Validate(registry);
    FlowDefinition result;
    result.initial = document.initial;
    for (const auto& [id,node] : document.scenes)
    {
        result.scenes.emplace(id,FlowDefinition::Node{node.routes});
    }
    return result;
}

void FlowDocument::Validate(const EventRegistry* registry) const
{
    for (const auto& [id,node] : scenes)
    {
        if (!std::isfinite(node.x) || !std::isfinite(node.y))
        {
            throw std::runtime_error("Invalid scene position: " + id);
        }
    }
    ValidateFlow(initial,scenes,registry);
}
}
