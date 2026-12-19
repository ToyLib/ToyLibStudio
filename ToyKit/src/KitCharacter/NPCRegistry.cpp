#include "FighterStates.h"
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

std::string GameName(std::filesystem::path assets)
{
    assets = assets.lexically_normal();
    if (assets.filename().empty()) assets = assets.parent_path();
    return assets.parent_path().filename().string();
}

class PlayerControlsBehavior final : public IBehavior
{
public:
    std::shared_ptr<IBehavior> controls;
    void OnInput(Prefab& body, const InputState& input) override { controls->OnInput(body, input); }
    void OnUpdate(Prefab& body, float dt) override { controls->OnUpdate(body, dt); }
    void OnCollision(Prefab& body, const CollisionEvent& e) override { controls->OnCollision(body, e); }
};

class IdleBehavior final : public IBehavior
{
public:
    explicit IdleBehavior(int clip) : mClip(clip) {}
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

CharacterStateRegistry::CharacterStateRegistry(CharacterRole forRole) : role(forRole)
{
    constexpr float max = std::numeric_limits<float>::max();
    conditions.Add("ToyKit.Elapsed", {"指定秒数が経過", {{"seconds", {0, max}}}, [](const auto& args) {
        return [seconds = args.at("seconds")](const AgentContext& ctx) { return ctx.Elapsed() >= seconds; };
    }});
    if (role == CharacterRole::Player)
    {
        behaviors.Add("ToyKit.Player", {"Player の C++ 入力", {}, {"idle"}, [](const auto&, const auto&, const auto&) {
            return std::make_unique<PlayerControlsBehavior>();
        }});
        behaviors.Add("ToyKit.Inactive", {"入力を受け付けない", {}, {}, [](const auto&, const auto&, const auto&) {
            return std::make_unique<IBehavior>();
        }});
        behaviors.Add("ToyKit.Lua", {"Player の Lua 入力", {}, {"idle"}, [](const auto&, const auto& state, const auto& assets) {
            auto script = std::make_unique<LuaBehavior>(NPCScriptPath(assets, state.script));
            script->SetPlayerState(GameName(assets), state.id);
            script->SetParameters(state.parameters);
            return script;
        }});
        conditions.Add("ToyKit.TargetLocked", {"ロックオン中", {}, [](const auto&) {
            return [](const AgentContext& ctx) { return static_cast<const Character&>(ctx.Body()).IsTargetLocked(); };
        }});
        conditions.Add("ToyKit.TargetReleased", {"ロック解除中", {}, [](const auto&) {
            return [](const AgentContext& ctx) { return !static_cast<const Character&>(ctx.Body()).IsTargetLocked(); };
        }});
        conditions.Add("ToyKit.Defeated", {"死亡時に優先", {}, [](const auto&) {
            return [](const AgentContext& ctx) { return static_cast<const Character&>(ctx.Body()).IsDefeated(); };
        }, true});
        conditions.Add("ToyKit.Dialogue", {"会話終了時に元の状態へ復帰", {}, [](const auto&) {
            return [](const AgentContext& ctx) { return ctx.InDialogue(); };
        }, true});
        return;
    }
    if (role == CharacterRole::Enemy || role == CharacterRole::Companion)
    {
        RegisterFighterStates(*this);
        return;
    }
    if (role != CharacterRole::NPC) throw std::invalid_argument("Unsupported state role");
    behaviors.Add("ToyKit.Idle", {"待機", {}, {"idle"},
        [](const CharacterData& c, const auto&, const auto&) { return std::make_unique<IdleBehavior>(c.motions.idle); }});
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

CharacterStateRegistry& CharacterStateRegistry::ForGame(const std::string& game, CharacterRole role)
{
    static std::map<std::pair<std::string, CharacterRole>, CharacterStateRegistry> games;
    return games.try_emplace(std::pair{game, role}, role).first->second;
}

const CharacterStateRegistry& CharacterStateRegistry::ForAssets(std::filesystem::path assets, CharacterRole role)
{
    return ForGame(GameName(assets), role);
}

void ValidateStateMachine(const CharacterData& c)
{
    if (c.role == CharacterRole::None || !c.behavior.machine)
        throw std::invalid_argument("State machine requires a character role");
    const bool fighter = c.role == CharacterRole::Enemy || c.role == CharacterRole::Companion;
    if (fighter && !c.hasCombat) throw std::invalid_argument("Fighter states require combat stats");
    const auto& machine = *c.behavior.machine;
    std::set<std::string> ids;
    for (const auto& state : machine.states)
    {
        if (!ValidId(state.id) || !ids.insert(state.id).second || state.behavior.empty())
            throw std::invalid_argument("Invalid or duplicate state: " + state.id);
        if (fighter && state.behavior == "ToyKit.Lua")
            throw std::invalid_argument(state.id + ": Lua requires NPC or Player role");
        if (state.behavior == "ToyKit.Lua" ? !ValidNPCScript(state.script) : !state.script.empty())
            throw std::invalid_argument(state.id + ": invalid script");
        CheckValues(state.parameters);
    }
    if (!ids.contains(machine.initial)) throw std::invalid_argument("Unknown initial state: " + machine.initial);
    if (fighter)
    {
        const auto dead = std::ranges::find(machine.transitions, "ToyKit.Defeated", &TransitionData::condition);
        if (dead == machine.transitions.end() || dead->from != "*" ||
            std::ranges::none_of(machine.states, [&](const auto& state) {
                return state.id == dead->to && state.behavior == "ToyKit.Inactive";
            })) throw std::invalid_argument("Fighter requires * -> ToyKit.Inactive via ToyKit.Defeated");
    }
    for (const auto& rule : machine.transitions)
    {
        if ((rule.from != "*" && !ids.contains(rule.from)) || !ids.contains(rule.to) ||
            rule.from == rule.to || rule.condition.empty())
            throw std::invalid_argument("Invalid transition: " + rule.from + " -> " + rule.to);
        CheckValues(rule.args);
    }
}

std::vector<std::string> ValidateCharacterStates(const CharacterData& c, const std::filesystem::path& assets,
                                            const CharacterStateRegistry& registry)
{
    ValidateStateMachine(c);
    if (registry.role != c.role) throw std::invalid_argument("State registry role mismatch");
    const auto& machine = *c.behavior.machine;
    for (const auto& state : machine.states)
    {
        const auto& spec = registry.behaviors.Get(state.behavior);
        for (const auto& motion : spec.motions)
        {
            if (c.role == CharacterRole::Player)
            {
                const auto binding = std::ranges::find(PlayerMotionBindings, motion, &PlayerMotionBinding::key);
                if (binding == std::end(PlayerMotionBindings) || c.player.motions.*binding->member < 0)
                    throw std::invalid_argument(state.id + ": missing player motion " + motion);
                continue;
            }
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

AgentStateBuilder BuildCharacterStates(const CharacterData& c, Prefab* target, const std::filesystem::path& assets,
                                 const CharacterStateRegistry& registry, bool preview, std::shared_ptr<IBehavior> controls, EnemyTargeting targeting)
{
    for (const auto& warning : ValidateCharacterStates(c, assets, registry))
        toy::LogWarn("[NPC] %s: %s", c.id.c_str(), warning.c_str());
    const auto& machine = *c.behavior.machine;
    AgentStateBuilder builder(machine.initial);
    if (c.role == CharacterRole::Player)
    {
        if (!controls) throw std::invalid_argument("Player controls required");
        builder.SetInitializer([controls](AgentContext& ctx) {
            controls->OnStart(ctx.Body());
            controls->OnEnter(ctx);
        });
        for (const auto& rule : machine.transitions)
            if (rule.condition == "ToyKit.Defeated")
                builder.AddRequiredTransition(rule.to, registry.conditions.Get(rule.condition).create(rule.args), rule.condition);
    }
    if (c.role == CharacterRole::Enemy || c.role == CharacterRole::Companion)
        ConfigureFighter(builder, c, target, targeting);
    else if (target) builder.SetTarget(target->GetTargetHandle());
    for (const auto& state : machine.states)
    {
        auto behavior = registry.behaviors.Get(state.behavior).create(c, state, assets);
        if (controls)
        {
            if (auto* player = dynamic_cast<PlayerControlsBehavior*>(behavior.get())) player->controls = controls;
            if (auto* lua = dynamic_cast<LuaBehavior*>(behavior.get()))
                lua->SetPlayerInput([controls, motions = c.player.motions](LuaBehavior& script, Prefab& prefab, const InputState& input) {
                    auto& body = static_cast<Character&>(prefab);
                    if (body.IsDefeated()) return;
                    if (auto* game = dynamic_cast<PlayerLuaControls*>(controls.get())) game->OnLuaInput(script, body, input);
                    else script.ReadPlayerInput(body, input, motions);
                });
        }
        if (preview)
        {
            if (auto* lua = dynamic_cast<LuaBehavior*>(behavior.get())) lua->EnablePreview();
        }
        builder.AddState(state.id, std::move(behavior));
    }
    for (const auto& rule : machine.transitions)
    {
        const auto& spec = registry.conditions.Get(rule.condition);
        if (c.role == CharacterRole::Player && rule.condition == "ToyKit.Defeated") continue;
        auto when = spec.create(rule.args);
        if (spec.required) builder.AddRequiredTransition(rule.to, std::move(when), rule.condition);
        else if (rule.from == "*") builder.AddGlobalTransition(rule.to, std::move(when), rule.condition);
        else builder.AddTransition(rule.from, rule.to, std::move(when), rule.condition);
    }
    return builder;
}

} // namespace toy::kit::character
