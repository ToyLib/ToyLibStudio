#include "FlowLoading.h"
#include "../../JsonDocument.h"
#include "../../KitEvent/EventFilterJson.h"
#include "KitCore/Flow/FlowJson.h"
#include "Utils/JsonHelper.h"
#include "../../KitStudio/Document/JsonDocument.h"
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

static FlowDocument DecodeFlow(const std::string& json)
{
    const auto data = nlohmann::json::parse(json);
    detail::CheckKeys(data, {"initial", "scenes"});
    for (const auto& node : data.at("scenes"))
    {
        detail::CheckKeys(node, {"x", "y", "routes"});
        for (const auto& route : node.at("routes"))
        {
            detail::CheckKeys(route, {"event", "filter", "count", "target"});
        }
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

FlowDefinition ReadFlow(const std::filesystem::path& file)
{
    return ParseFlow(ReadJsonSource(file));
}

std::optional<FlowDefinition> LoadFlow(const std::filesystem::path& file)
{
    return detail::LoadFlowFile(file, nullptr);
}

std::optional<FlowDefinition> detail::LoadFlowFile(const std::filesystem::path& file, const EventRegistry* registry)
{
    if (file.empty() || !std::filesystem::exists(file))
    {
        return std::nullopt;
    }
    return BuildFlow(DecodeFlow(ReadJsonSource(file)), registry);
}

FlowDocument ReadFlowDocument(const std::filesystem::path& file)
{
    return ParseFlowDocument(ReadJsonSource(file));
}

void SaveFlow(const DefinitionPaths& paths, const FlowDocument& flow, const FlowDocument* original)
{
    const auto file = paths.RequireDefinitionFile(DefinitionPaths::Flow());
    flow.Validate();
    detail::SaveDefinition(file, flow, original, ReadFlowDocument, [](const auto& value) { return nlohmann::json(value); });
}
}
