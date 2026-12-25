#include "../JsonDocument.h"
#include "../JsonKeys.h"
#include "KitCore/FlowDefinition.h"
#include "KitStudio/GearPaths.h"
#include "Utils/JsonHelper.h"
#include <cmath>
#include <fstream>
#include <set>
#include <stdexcept>

namespace toy::kit {
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(FlowDefinition::Route, signal, target)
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
        // 1 つのシーンでは信号名から遷移先を一意に決める。他のシーンと同じ信号名は使える。
        std::set<std::string> signals;
        for (const auto& route : node.routes)
        {
            if (route.signal.empty() || !signals.insert(route.signal).second)
            {
                throw std::runtime_error(id + ": empty or duplicate signal " + route.signal);
            }
            if (!scenes.count(route.target))
            {
                throw std::runtime_error(id + ": choose a destination for " + route.signal);
            }
        }
    }
}

FlowDefinition FlowDefinition::Load(const std::filesystem::path& file)
{
    const auto data = nlohmann::json::parse(std::ifstream(file));
    detail::CheckKeys(data, {"initial", "scenes"});
    for (const auto& node : data.at("scenes"))
    {
        detail::CheckKeys(node, {"x", "y", "routes"});
        for (const auto& route : node.at("routes"))
            detail::CheckKeys(route, {"signal", "target"});
    }
    auto flow = data.get<FlowDefinition>();
    flow.Validate();
    return flow;
}

void FlowDefinition::Save(const std::filesystem::path& file, const FlowDefinition* original) const
{
    Validate();
    detail::SaveDefinition(file, *this, original, Load, [](const auto& value) { return nlohmann::json(value); });
}
}
