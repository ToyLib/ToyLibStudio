#include "../JsonDocument.h"
#include "../KitEvent/EventFilterJson.h"
#include "KitCore/FlowDefinition.h"
#include "KitStudio/GearPaths.h"
#include "Utils/JsonHelper.h"
#include <cmath>
#include <fstream>
#include <algorithm>
#include <stdexcept>

namespace toy::kit {
void to_json(nlohmann::json& j, const FlowDefinition::Route& route)
{
    j = {{"target",route.target}};
    detail::WriteFilter(j, route.when);
}
void from_json(const nlohmann::json& j, FlowDefinition::Route& route)
{
    route = {detail::ReadFilter(j), j.at("target").get<std::string>()};
}
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(FlowDefinition::Node, x, y, routes)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(FlowDefinition, initial, scenes)

bool FlowDefinition::CanAddScene(const std::string& id) const
{
    return GearPaths::ValidId(id) && !scenes.contains(id);
}

void FlowDefinition::AddScene(const std::string& id, float x, float y)
{
    if (!CanAddScene(id) || !std::isfinite(x) || !std::isfinite(y))
        throw std::runtime_error("Invalid or duplicate scene: " + id);
    scenes.emplace(id, Node{x, y, {}});
    if (initial.empty()) initial = id;
}

void FlowDefinition::RemoveScene(std::string id)
{
    if (!scenes.erase(id)) return;
    for (auto& [name, node] : scenes)
        std::erase_if(node.routes, [&](const auto& route) { return route.target == id; });
    if (initial == id) initial.clear();
}

void FlowDefinition::Validate() const
{
    if (!scenes.count(initial))
    {
        throw std::runtime_error("Select an initial scene.");
    }
    for (const auto& [id, node] : scenes)
    {
        if (!GearPaths::ValidId(id) || !std::isfinite(node.x) || !std::isfinite(node.y))
        {
            throw std::runtime_error("Invalid scene: " + id);
        }
        std::vector<EventFilter> seen;
        for (const auto& route : node.routes)
        {
            route.when.Validate();
            if (std::ranges::find(seen, route.when) != seen.end())
                throw std::runtime_error(id + ": duplicate condition " + route.when.event);
            seen.push_back(route.when);
            if (!scenes.count(route.target))
            {
                throw std::runtime_error(id + ": choose a destination for " + route.when.event);
            }
        }
    }
}

FlowDefinition ParseFlow(const std::string& json)
{
    const auto data = nlohmann::json::parse(json);
    detail::CheckKeys(data, {"initial", "scenes"});
    for (const auto& node : data.at("scenes"))
    {
        detail::CheckKeys(node, {"x", "y", "routes"});
        for (const auto& route : node.at("routes"))
            detail::CheckKeys(route, {"event", "filter", "count", "target"});
    }
    auto flow = data.get<FlowDefinition>();
    flow.Validate();
    return flow;
}

std::string FlowJson(const FlowDefinition& flow)
{
    flow.Validate();
    return nlohmann::json(flow).dump(2);
}

FlowDefinition ReadFlow(const std::filesystem::path& file)
{
    std::ifstream input(file, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot read flow: " + file.string());
    return ParseFlow(std::string(std::istreambuf_iterator<char>(input), {}));
}

void SaveFlow(const std::filesystem::path& file, const FlowDefinition& flow, const FlowDefinition* original)
{
    flow.Validate();
    detail::SaveDefinition(file, flow, original, ReadFlow, [](const auto& value) { return nlohmann::json(value); });
}
}
