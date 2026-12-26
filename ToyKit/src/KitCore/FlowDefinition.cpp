#include "../JsonDocument.h"
#include "../KitEvent/EventFilterJson.h"
#include "KitCore/FlowDefinition.h"
#include "KitCore/DefinitionPaths.h"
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
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(FlowDocument::Node, x, y, routes)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(FlowDocument, initial, scenes)

bool FlowDocument::CanAddScene(const std::string& id) const
{
    return DefinitionPaths::ValidId(id) && !scenes.contains(id);
}

void FlowDocument::AddScene(const std::string& id, float x, float y)
{
    if (!CanAddScene(id) || !std::isfinite(x) || !std::isfinite(y))
        throw std::runtime_error("Invalid or duplicate scene: " + id);
    scenes.emplace(id, Node{x, y, {}});
    if (initial.empty()) initial = id;
}

void FlowDocument::RemoveScene(std::string id)
{
    if (!scenes.erase(id)) return;
    for (auto& [name, node] : scenes)
        std::erase_if(node.routes, [&](const auto& route) { return route.target == id; });
    if (initial == id) initial.clear();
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
                throw std::runtime_error(id + ": duplicate condition " + route.when.event);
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
    Validate();
    FlowDefinition result;
    result.initial = initial;
    for (const auto& [id,node] : scenes)
        result.scenes.emplace(id,FlowDefinition::Node{node.routes});
    return result;
}

void FlowDocument::Validate(const EventRegistry* registry) const
{
    for (const auto& [id,node] : scenes)
        if (!std::isfinite(node.x) || !std::isfinite(node.y))
            throw std::runtime_error("Invalid scene position: " + id);
    ValidateFlow(initial,scenes,registry);
}

static FlowDocument DecodeFlow(const std::string& json)
{
    const auto data = nlohmann::json::parse(json);
    detail::CheckKeys(data, {"initial", "scenes"});
    for (const auto& node : data.at("scenes"))
    {
        detail::CheckKeys(node, {"x", "y", "routes"});
        for (const auto& route : node.at("routes"))
            detail::CheckKeys(route, {"event", "filter", "count", "target"});
    }
    return data.get<FlowDocument>();
}

FlowDefinition ParseFlow(const std::string& json)
{
    return DecodeFlow(json).Build();
}

FlowDocument ParseFlowDocument(const std::string& json)
{
    auto flow = DecodeFlow(json);
    flow.Validate();
    return flow;
}

std::string FlowJson(const FlowDocument& flow)
{
    flow.Validate();
    return nlohmann::json(flow).dump(2);
}

static std::string ReadFlowText(const std::filesystem::path& file)
{
    std::ifstream input(file, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot read flow: " + file.string());
    return std::string(std::istreambuf_iterator<char>(input), {});
}

FlowDefinition ReadFlow(const std::filesystem::path& file)
{
    return ParseFlow(ReadFlowText(file));
}

FlowDocument ReadFlowDocument(const std::filesystem::path& file)
{
    return ParseFlowDocument(ReadFlowText(file));
}

void SaveFlow(const std::filesystem::path& file, const FlowDocument& flow, const FlowDocument* original)
{
    flow.Validate();
    detail::SaveDefinition(file, flow, original, ReadFlowDocument, [](const auto& value) { return nlohmann::json(value); });
}
}
