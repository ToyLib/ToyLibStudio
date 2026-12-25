#include "../JsonDocument.h"
#include "KitCharacter/CharacterBehavior.h"
#include "KitStudio/GearPaths.h"
#include "Utils/JsonHelper.h"
#include <algorithm>
#include <fstream>
#include "../CharacterProfile.h"
#include "../JsonKeys.h"

namespace toy::kit::runtime {
namespace {
using Json = nlohmann::json;
constexpr const char* Names[]{"Change", "Push", "Pop", "Reset"};
}

void ValidateStructure(const StateGraph& d)
{
    const auto& t = d.agent.targeting;
    if (!(t.switchCooldownSec >= 0 && t.switchCooldownSec <= 10) ||
        !(d.agent.detectionDistance >= 1 && d.agent.detectionDistance <= 100) ||
        (t.policy != TargetPolicy::Nearest && t.policy != TargetPolicy::LowestHp))
    {
        throw std::invalid_argument("Agent の検知距離は 1〜100 m、切替間隔は 0〜10 秒で指定してください。");
    }
    if (!GearPaths::ValidId(d.id))
    {
        throw std::invalid_argument("Invalid definition ID: " + d.id);
    }
    std::set<std::string> ids;
    for (const auto& row : d.states)
    {
        if (!GearPaths::ValidId(row.id) || !ids.insert(row.id).second)
        {
            throw std::invalid_argument("Invalid or duplicate state: " + row.id);
        }
    }
    if (!ids.contains(d.initial))
    {
        throw std::invalid_argument("Unknown initial state: " + d.initial);
    }
    for (const auto& r : d.transitions)
    {
        if ((r.from != "*" && !ids.contains(r.from)) ||
            (r.operation == Operation::Pop ? !r.to.empty() : !ids.contains(r.to) || r.to == r.from))
        {
            throw std::invalid_argument("Invalid transition " + r.from + " -> " + r.to);
        }
    }
}

static StateGraph DecodeDefinition(const Json& root, const std::string& expectedId)
{
    toy::kit::detail::CheckKeys(root, {"id", "version", "initial", "agent", "states", "transitions"});
    StateGraph d;
    if (root.contains("agent"))
    {
        const auto& a = root.at("agent");
        toy::kit::detail::CheckKeys(a, {"policy", "switchCooldownSec", "detectionDistance"});
        const auto policy = a.at("policy").get<std::string>();
        if (policy == "LowestHp")
        {
            d.agent.targeting.policy = TargetPolicy::LowestHp;
        }
        else if (policy != "Nearest")
        {
            throw std::invalid_argument("Unknown Agent policy: " + policy);
        }
        d.agent.targeting.switchCooldownSec = a.at("switchCooldownSec").get<float>();
        d.agent.detectionDistance = a.at("detectionDistance").get<float>();
    }
    d.id = root.at("id");
    if (root.at("version") != 1 || expectedId != d.id)
    {
        throw std::invalid_argument("Invalid version or ID: " + d.id);
    }
    d.initial = root.at("initial");
    for (const auto& r : root.at("states").get_ref<const Json::array_t&>())
    {
        toy::kit::detail::CheckKeys(r, {"id", "behavior", "implementation", "parameterSchema", "parameters"});
        d.states.push_back({r.at("id"), r.at("behavior"), {}, r.value("parameters", character::BehaviorArgs{}), r.value("implementation", "C++"),
                            r.value("parameterSchema", "")});
    }
    for (const auto& r : root.at("transitions").get_ref<const Json::array_t&>())
    {
        toy::kit::detail::CheckKeys(r, {"from", "to", "condition", "event", "operation"});
        auto op = r.value("operation", "Change");
        auto pos = std::ranges::find(Names, op);
        if (pos == std::end(Names))
        {
            throw std::invalid_argument("Unknown operation: " + op);
        }
        if (r.contains("event") == r.contains("condition"))
            throw std::invalid_argument("Expected exactly one of event or condition");
        auto condition = r.value("condition", "");
        if (condition.starts_with(EventPrefix))
            throw std::invalid_argument("Event references require the event key");
        if (r.contains("event"))
        {
            const auto name = r.at("event").get<std::string>();
            if (!ValidEvent(name)) throw std::invalid_argument("Invalid event: " + name);
            condition = std::string(EventPrefix) + name;
        }
        d.transitions.push_back({r.at("from"), r.value("to", ""), condition, Operation(pos - Names)});
    }
    ValidateStructure(d);
    return d;
}

StateGraph ReadDefinition(const std::filesystem::path& file)
{
    TOY_PROFILE_SCOPE(graph);
    std::ifstream input(file);
    if (!input)
    {
        throw std::runtime_error("Missing behavior " + file.string());
    }
    return DecodeDefinition(Json::parse(input), file.stem().string());
}

StateGraph ParseDefinition(const std::string& json, const std::string& expectedId)
{
    return DecodeDefinition(Json::parse(json), expectedId);
}

std::string DefinitionJson(const StateGraph& d)
{
    Json root{{"id", d.id}, {"version", 1}, {"initial", d.initial}, {"states", Json::array()}, {"transitions", Json::array()}};
    const auto& t = d.agent.targeting;
    root["agent"] = {{"policy", t.policy == TargetPolicy::Nearest ? "Nearest" : "LowestHp"},
                     {"switchCooldownSec", t.switchCooldownSec}, {"detectionDistance", d.agent.detectionDistance}};
    for (const auto& row : d.states)
    {
        Json s{{"id", row.id}, {"behavior", row.behavior}, {"implementation", row.implementation}};
        if (!row.parameterSchema.empty())
        {
            s["parameterSchema"] = row.parameterSchema;
        }
        if (!row.parameters.empty())
        {
            s["parameters"] = row.parameters;
        }
        root["states"].push_back(s);
    }
    for (const auto& r : d.transitions)
    {
        Json t{{"from", r.from}};
        if (r.condition.starts_with(EventPrefix))
        {
            auto name = r.condition.substr(EventPrefix.size());
            if (!ValidEvent(name)) throw std::invalid_argument("Invalid event: " + name);
            t["event"] = name;
        }
        else t["condition"] = r.condition;
        if (r.operation != Operation::Pop)
        {
            t["to"] = r.to;
        }
        if (r.operation != Operation::Change)
        {
            t["operation"] = Names[int(r.operation)];
        }
        root["transitions"].push_back(t);
    }
    return root.dump(2);
}

// C++ の構造と Agent を保ち、状態ごとの実装・設定だけを記録する。
std::string BehaviorOverrides(const StateGraph& original, const StateGraph& edited)
{
    auto check = original;
    Json changes = Json::object();
    for (auto& base : check.states)
    {
        const auto it = std::ranges::find(edited.states, base.id, &character::StateDefinition::id);
        if (it == edited.states.end())
        {
            throw std::invalid_argument("Missing native state: " + base.id);
        }
        Json row = Json::object();
        if (base.behavior != it->behavior)
        {
            row["behavior"] = it->behavior;
        }
        if (base.implementation != it->implementation)
        {
            row["implementation"] = it->implementation;
        }
        if (base.parameterSchema != it->parameterSchema)
        {
            row["parameterSchema"] = it->parameterSchema;
        }
        for (const auto& [key, value] : it->parameters)
        {
            if (!base.parameters.contains(key) || base.parameters.at(key) != value)
            {
                row["parameters"][key] = value;
            }
        }
        for (const auto& [key, value] : base.parameters)
        {
            if (!it->parameters.contains(key))
            {
                row["parameters"][key] = nullptr;
            }
        }
        if (!row.empty())
        {
            changes[base.id] = std::move(row);
        }
        base = *it;
    }
    if (DefinitionJson(check) != DefinitionJson(edited))
    {
        throw std::invalid_argument("C++ で定義されたステート構造・遷移・Agent は変更できません。");
    }
    return Json{{"version", 1}, {"graph", original.id}, {"states", changes}}.dump(2) + "\n";
}

StateGraph ApplyOverrides(const StateGraph& original, const std::filesystem::path& file)
{
    if (std::filesystem::symlink_status(file).type() == std::filesystem::file_type::not_found)
    {
        return original;
    }
    if (std::filesystem::is_symlink(file) || !std::filesystem::is_regular_file(file))
    {
        throw std::runtime_error("Invalid override file: " + file.string());
    }
    std::ifstream input(file);
    const auto root = Json::parse(input);
    if (root.size() != 3 || root.at("version") != 1 || !root.at("states").is_object())
    {
        throw std::invalid_argument("Invalid Behavior overrides: " + file.string());
    }
    // Designer で別の原本に切り替えたときは、以前の原本の設定を流用しない。
    if (root.at("graph").get<std::string>() != original.id)
    {
        return original;
    }
    auto graph = original;
    for (const auto& [id, patch] : root.at("states").items())
    {
        auto row = std::ranges::find(graph.states, id, &character::StateDefinition::id);
        if (row == graph.states.end() || !patch.is_object())
        {
            throw std::invalid_argument("Invalid override state: " + id);
        }
        for (const auto& [key, value] : patch.items())
        {
            if (key == "behavior")
            {
                value.get_to(row->behavior);
            }
            else if (key == "implementation")
            {
                value.get_to(row->implementation);
            }
            else if (key == "parameterSchema")
            {
                value.get_to(row->parameterSchema);
            }
            else if (key == "parameters" && value.is_object())
            {
                for (const auto& [name, parameter] : value.items())
                {
                    if (parameter.is_null())
                    {
                        row->parameters.erase(name);
                    }
                    else
                    {
                        row->parameters[name] = parameter.get<float>();
                    }
                }
            }
            else
            {
                throw std::invalid_argument("Invalid override field: " + id + "." + key);
            }
        }
    }
    return graph;
}

void WriteDefinition(const std::filesystem::path& dir, const StateGraph& d, const StateGraph* original)
{
    ValidateStructure(d);
    std::filesystem::create_directories(dir);
    auto file = dir / (d.id + ".json");
    auto json = Json::parse(DefinitionJson(d));
    detail::SaveDefinition(file, json, original, ReadDefinition, [](const auto& value) {
        return Json::parse(DefinitionJson(value));
    });
}
} // namespace toy::kit::runtime
