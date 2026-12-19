#include "KitCharacter/NPCRegistry.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitGameplay/MovementUtil.h"
#include "KitScript/LuaBehavior.h"
#include "Utils/Log.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace toy::kit::character {
namespace {

class IdleState final : public IBehavior
{
public:
    explicit IdleState(int clip) : mClip(clip) {}
    void OnEnter(AgentContext& ctx) override { ctx.Body().PlayAnimation(mClip); }
private:
    int mClip;
};

void CheckArgs(const BehaviorArgs& values, const std::map<std::string, ArgumentSpec>& specs,
               const std::string& label)
{
    for (const auto& [key, value] : values)
    {
        const auto it = specs.find(key);
        if (it == specs.end() || !std::isfinite(value) || value < it->second.min || value > it->second.max)
            throw std::invalid_argument(label + ": invalid argument " + key);
    }
    for (const auto& [key, spec] : specs)
        if (spec.required && !values.contains(key))
            throw std::invalid_argument(label + ": missing argument " + key);
}

void CheckValues(const BehaviorArgs& args)
{
    for (const auto& [key, number] : args)
        if (key.empty() || !std::isfinite(number)) throw std::invalid_argument("Invalid state value: " + key);
}

} // namespace

NPCRegistry::NPCRegistry()
{
    behaviors.Add("ToyKit.Idle", {"待機", {}, {"idle"},
        [](const CharacterData& c, const auto&, const auto&) { return std::make_unique<IdleState>(c.motions.idle); }});
    behaviors.Add("ToyKit.Wander", {"配置位置の周辺を徘徊", {{"radius", {.01f, 25.f, false}}}, {"idle", "wander"},
        [](const CharacterData& c, const BehaviorStateData& state, const auto&) {
            auto settings = c;
            if (state.parameters.contains("radius")) settings.behavior.wanderRadius = state.parameters.at("radius");
            return BuildNPCBehavior(settings, Routine::Wander, nullptr);
        }});
    behaviors.Add("ToyKit.Flee", {"対象から逃げる", {}, {"idle", "flee"},
        [](const CharacterData& c, const auto&, const auto&) { return BuildNPCBehavior(c, Routine::Flee, nullptr); }});
    behaviors.Add("ToyKit.Chase", {"対象を追いかける", {}, {"idle", "chase"},
        [](const CharacterData& c, const auto&, const auto&) { return BuildNPCBehavior(c, Routine::Chase, nullptr); }});
    behaviors.Add("ToyKit.Lua", {"Lua スクリプト", {}, {"idle", "wander"},
        [](const CharacterData& c, const BehaviorStateData& state, const auto& assets) {
            auto settings = c;
            settings.behavior.script = state.script;
            settings.behavior.scriptParameters = state.parameters;
            return BuildNPCBehavior(settings, Routine::Lua, nullptr, assets);
        }});

    conditions.Add("ToyKit.HasTarget", {"対象がいる", {}, [](const auto&) {
        return [](const AgentContext& ctx) { return ctx.Target() != nullptr; };
    }});
    conditions.Add("ToyKit.NoTarget", {"対象がいない", {}, [](const auto&) {
        return [](const AgentContext& ctx) { return ctx.Target() == nullptr; };
    }});
    constexpr float max = std::numeric_limits<float>::max();
    conditions.Add("ToyKit.Elapsed", {"指定秒数が経過", {{"seconds", {0, max}}}, [](const auto& args) {
        return [seconds = args.at("seconds")](const AgentContext& ctx) { return ctx.Elapsed() >= seconds; };
    }});
    for (bool near : {false, true})
        conditions.Add(near ? "ToyKit.TargetWithin" : "ToyKit.TargetBeyond",
            {near ? "対象が指定距離以内" : "対象が指定距離より遠い", {{"distance", {0, max}}},
             [near](const auto& args) {
                 return [near, distance = args.at("distance")](const AgentContext& ctx) {
                     const auto* target = ctx.Target();
                     if (!target) return false;
                     const auto d = GetDistanceXZ(ctx.Body(), target->GetPosition());
                     return near ? d <= distance : d > distance;
                 };
             }});
}

NPCRegistry& NPCRegistry::ForGame(const std::string& game)
{
    static std::map<std::string, NPCRegistry> games;
    return games[game];
}

const NPCRegistry& NPCRegistry::ForAssets(std::filesystem::path assets)
{
    assets = assets.lexically_normal();
    if (assets.filename().empty()) assets = assets.parent_path();
    return ForGame(assets.parent_path().filename().string());
}

void ValidateStateMachine(const CharacterData& c)
{
    if (c.role != CharacterRole::NPC || !c.behavior.machine)
        throw std::invalid_argument("State machine requires NPC role");
    const auto& machine = *c.behavior.machine;
    std::set<std::string> ids;
    for (const auto& state : machine.states)
    {
        if (!ValidId(state.id) || !ids.insert(state.id).second || state.behavior.empty())
            throw std::invalid_argument("Invalid or duplicate NPC state: " + state.id);
        if (state.behavior == "ToyKit.Lua" ? !ValidNPCScript(state.script) : !state.script.empty())
            throw std::invalid_argument(state.id + ": invalid script");
        CheckValues(state.parameters);
    }
    if (!ids.contains(machine.initial)) throw std::invalid_argument("Unknown initial state: " + machine.initial);
    for (const auto& rule : machine.transitions)
    {
        if ((rule.from != "*" && !ids.contains(rule.from)) || !ids.contains(rule.to) ||
            rule.from == rule.to || rule.condition.empty())
            throw std::invalid_argument("Invalid transition: " + rule.from + " -> " + rule.to);
        CheckValues(rule.args);
    }
}

std::vector<std::string> ValidateNPCStates(const CharacterData& c, const std::filesystem::path& assets,
                                            const NPCRegistry& registry)
{
    ValidateStateMachine(c);
    const auto& machine = *c.behavior.machine;
    for (const auto& state : machine.states)
    {
        const auto& spec = registry.behaviors.Get(state.behavior);
        for (const auto& motion : spec.motions)
        {
            const auto binding = std::ranges::find(MotionBindings, motion, &MotionBinding::key);
            if (binding == std::end(MotionBindings) || !c.UsesMotion(*binding) || c.motions.*binding->member < 0)
                throw std::invalid_argument(state.id + ": missing motion " + motion);
        }
        if (state.behavior == "ToyKit.Lua")
        {
            const auto path = NPCScriptPath(assets, state.script);
            if (path.empty() || !std::filesystem::is_regular_file(path))
                throw std::invalid_argument(state.id + ": missing Lua file " + state.script);
        }
        else CheckArgs(state.parameters, spec.parameters, state.id);
    }

    std::vector<std::string> warnings;
    const auto& rules = machine.transitions;
    for (auto it = rules.begin(); it != rules.end(); ++it)
    {
        const auto& spec = registry.conditions.Get(it->condition);
        if (spec.required && it->from != "*") throw std::invalid_argument("Required condition must use *");
        CheckArgs(it->args, spec.args, it->condition);
        if (it->from != "*" && std::any_of(rules.begin(), it, [&](const auto& prior) {
            return prior.from == it->from && prior.condition == it->condition && prior.args == it->args;
        })) warnings.push_back("Shadowed transition: " + it->from + " -> " + it->to);
    }
    std::set<std::string> reachable{machine.initial};
    for (size_t previous = 0; previous != reachable.size(); )
    {
        previous = reachable.size();
        for (const auto& rule : rules)
            if (rule.from == "*" || reachable.contains(rule.from)) reachable.insert(rule.to);
    }
    for (const auto& state : machine.states)
        if (!reachable.contains(state.id)) warnings.push_back("Unreachable state: " + state.id);
    return warnings;
}

AgentStateBuilder BuildNPCStates(const CharacterData& c, Prefab* target, const std::filesystem::path& assets,
                                 const NPCRegistry& registry, bool preview)
{
    for (const auto& warning : ValidateNPCStates(c, assets, registry))
        toy::LogWarn("[NPC] %s: %s", c.id.c_str(), warning.c_str());
    const auto& machine = *c.behavior.machine;
    AgentStateBuilder builder(machine.initial);
    if (target) builder.SetTarget(target->GetTargetHandle());
    for (const auto& state : machine.states)
    {
        auto behavior = registry.behaviors.Get(state.behavior).create(c, state, assets);
        if (preview)
        {
            if (auto* lua = dynamic_cast<LuaBehavior*>(behavior.get())) lua->EnablePreview();
        }
        builder.AddState(state.id, std::move(behavior));
    }
    for (const auto& rule : machine.transitions)
    {
        const auto& spec = registry.conditions.Get(rule.condition);
        auto when = spec.create(rule.args);
        if (spec.required) builder.AddRequiredTransition(rule.to, std::move(when), rule.condition);
        else if (rule.from == "*") builder.AddGlobalTransition(rule.to, std::move(when), rule.condition);
        else builder.AddTransition(rule.from, rule.to, std::move(when), rule.condition);
    }
    return builder;
}

} // namespace toy::kit::character
