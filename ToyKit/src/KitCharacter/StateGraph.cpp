#include "KitCharacter/CharacterRuntime.h"
#include "KitStudio/StudioPaths.h"
#include "Utils/JsonHelper.h"
#include <algorithm>
#include <fstream>

namespace toy::kit::runtime {
namespace {
using Json = nlohmann::json;
auto& Installers()
{
    static std::map<std::string, CharacterRegistry::Install> installers;
    return installers;
}
constexpr const char* Names[]{"Change", "Push", "Pop", "Reset"};

void Structure(const StateGraph& d)
{
    if (!StudioPaths::ValidId(d.id)) throw std::invalid_argument("Invalid definition ID: " + d.id);
    std::set<std::string> ids;
    for (const auto& row : d.states)
        if (!StudioPaths::ValidId(row.id) || !ids.insert(row.id).second)
            throw std::invalid_argument("Invalid or duplicate state: " + row.id);
    if (!ids.contains(d.initial)) throw std::invalid_argument("Unknown initial state: " + d.initial);
    for (const auto& r : d.transitions)
        if ((r.from != "*" && !ids.contains(r.from)) ||
            (r.operation == Operation::Pop ? !r.to.empty() : !ids.contains(r.to) || r.to == r.from))
            throw std::invalid_argument("Invalid transition " + r.from + " -> " + r.to);
}
}

void CharacterRegistry::Publish(std::string game, Install install)
{
    Installers().insert_or_assign(std::move(game), std::move(install));
}

CharacterRegistry CharacterRegistry::ForProject(const std::filesystem::path& game, const character::CharacterData& data)
{
    CharacterRegistry registry;
    const auto it = Installers().find(game.filename().string());
    if (it != Installers().end()) it->second(registry, game / "Assets");
    registry.Standard(data);
    return registry;
}

void CharacterRegistry::Validate(const character::CharacterData& data, const StateGraph& d) const
{
    Structure(d);
    if (d.id != data.stateGraph) throw std::invalid_argument("Expected behavior " + data.stateGraph);
    for (const auto& row : d.states)
    {
        if (!behaviors.contains(row.behavior)) throw std::invalid_argument(row.id + ": unknown behavior " + row.behavior);
        const auto& spec = behaviors.at(row.behavior);
        for (const auto& action : spec.requiredActions)
            if (!actions.contains(action) || std::ranges::find(data.actions, action) == data.actions.end())
                throw std::invalid_argument(row.id + ": missing action " + action);
        for (const auto& [key, value] : row.parameters)
            if (!spec.defaults.contains(key) || !std::isfinite(value) || value < 0)
                throw std::invalid_argument(row.id + ": invalid parameter " + key);
    }
    for (const auto& action : data.actions)
        if (!actions.contains(action) || (actions.at(action).playerOnly && data.role != character::CharacterRole::Player)) throw std::invalid_argument("Unknown action " + action);
    for (const auto& r : d.transitions)
        if (!conditions.contains(r.condition)) throw std::invalid_argument(r.from + ": unknown condition " + r.condition);
}

StateGraph ReadDefinition(const std::filesystem::path& file)
{
    std::ifstream input(file);
    if (!input) throw std::runtime_error("Missing behavior " + file.string());
    const auto root = Json::parse(input);
    StateGraph d;
    d.id = root.at("id");
    if (root.at("version") != 1 || file.stem() != d.id) throw std::invalid_argument("Invalid version or ID: " + d.id);
    d.initial = root.at("initial");
    for (const auto& r : root.at("states").get_ref<const Json::array_t&>())
        d.states.push_back({r.at("id"), r.at("behavior"), {}, r.value("parameters", character::BehaviorArgs{})});
    for (const auto& r : root.at("transitions").get_ref<const Json::array_t&>())
    {
        auto op = r.value("operation", "Change");
        auto pos = std::ranges::find(Names, op);
        if (pos == std::end(Names)) throw std::invalid_argument("Unknown operation: " + op);
        d.transitions.push_back({r.at("from"), r.value("to", ""), r.at("condition"), Operation(pos - Names)});
    }
    Structure(d);
    return d;
}

std::string DefinitionJson(const StateGraph& d)
{
    Json root{{"id", d.id}, {"version", 1}, {"initial", d.initial}, {"states", Json::array()}, {"transitions", Json::array()}};
    for (const auto& row : d.states)
    {
        Json s{{"id", row.id}, {"behavior", row.behavior}};
        if (!row.parameters.empty()) s["parameters"] = row.parameters;
        root["states"].push_back(s);
    }
    for (const auto& r : d.transitions)
    {
        Json t{{"from", r.from}, {"condition", r.condition}};
        if (r.operation != Operation::Pop) t["to"] = r.to;
        if (r.operation != Operation::Change) t["operation"] = Names[int(r.operation)];
        root["transitions"].push_back(t);
    }
    return root.dump(2);
}

void WriteDefinition(const std::filesystem::path& dir, const StateGraph& d, bool overwrite)
{
    Structure(d);
    std::filesystem::create_directories(dir);
    auto file = dir / (d.id + ".json");
    auto json = Json::parse(DefinitionJson(d));
    if (std::filesystem::is_symlink(file) || !(overwrite ? JsonHelper::ReplaceWithBackup(file, json)
                                                       : JsonHelper::CreateNewFile(file, json)))
        throw std::runtime_error("Cannot save " + file.string());
}
} // namespace toy::kit::runtime
