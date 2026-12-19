#include "KitCharacter/CharacterRuntime.h"
#include "KitStudio/StudioPaths.h"
#include "Utils/JsonHelper.h"
#include <fstream>
#include "Input/InputSystem.h"
#include "KitGameplay/MovementUtil.h"
#include <algorithm>

namespace toy::kit::runtime {

void CharacterStateMachine::Start(std::string initial, std::set<std::string> ids, Notify callback)
{
    if (!frames.empty() || !ids.contains(initial)) throw std::invalid_argument("Invalid initial state: " + initial);
    states = std::move(ids);
    notify = std::move(callback);
    frames.push_back({std::move(initial)});
    notify(Current(), Phase::Enter);
}

void CharacterStateMachine::Stop()
{
    while (!frames.empty())
    {
        notify(Current(), Phase::Exit);
        frames.pop_back();
    }
}

bool CharacterStateMachine::Apply(const Transition& t)
{
    if (frames.empty()) return false;
    if (t.operation == Operation::Pop)
    {
        if (frames.size() == 1) return false;
        notify(Current(), Phase::Exit);
        frames.pop_back();
        notify(Current(), Phase::Resume);
        return true;
    }
    if (!states.contains(t.to)) return false;
    if (t.operation == Operation::Reset) Stop();
    else
    {
        if (std::ranges::any_of(frames, [&](const Frame& f) { return f.id == t.to; })) return false;
        if (t.operation == Operation::Push) notify(Current(), Phase::Suspend);
        else
        {
            notify(Current(), Phase::Exit);
            frames.pop_back();
        }
    }
    frames.push_back({t.to});
    notify(Current(), Phase::Enter);
    return true;
}

std::optional<Transition> RuleBasedAgent::Decide(const std::string& current, const Observation& info) const
{
    // Mandatory resets precede normal rules. Preserve author order within each group.
    for (bool reset : {true, false})
        for (const auto& r : rules)
            if ((r.request.operation == Operation::Reset) == reset &&
                (r.from == "*" || r.from == current) && r.request.to != current && r.when(info))
                return r.request;
    return {};
}

ActionResult ActionController::Request(Character& body, const ActionRequest& request, const char*& reason) const
{
    const auto it = actions.find(request.id);
    if (it == actions.end()) { reason = "not equipped"; return ActionResult::Unavailable; }
    const auto& spec = it->second;
    if (!body.IsActive()) reason = "inactive";
    else if (body.IsDefeated()) reason = "defeated";
    else if (body.IsHitStopping()) reason = "hit stop";
    else if (!body.IsMovable()) reason = "movement locked";
    else if (!spec.handler) reason = "missing service";
    else if (spec.requiresInput && !request.input) reason = "input required";
    else if (spec.handler(body, request)) { reason = ""; return ActionResult::Started; }
    else if (request.id == "ToyKit.Jump" && !body.IsGrounded()) reason = "not grounded";
    else if (request.id == "ToyKit.FaceTarget") reason = "no active target";
    else reason = "handler declined";
    return ActionResult::Rejected;
}

void CharacterRegistry::RegisterAction(ActionSpec spec)
{
    const auto id = spec.id;
    if (id.find('.') == std::string::npos || id.starts_with('.') || id.ends_with('.') ||
        spec.description.empty() || (!spec.handler && spec.service.empty()) ||
        !actions.emplace(id, std::move(spec)).second)
        throw std::invalid_argument("Invalid or duplicate Action " + id);
}

void CharacterRegistry::Standard(const character::CharacterData& data)
{
    if (standardInstalled) return;
    standardInstalled = true;
    if (data.role == character::CharacterRole::Player)
    {
        const auto motions = data.player.motions;
        RegisterAction({"ToyKit.Move", "入力で移動する", [motions](Character& actor, const ActionRequest& request) {
            if (!request.input || actor.IsPlayingAnimationOnce()) return false;
            actor.ApplyMovementInput(*request.input);
            actor.PlayAnimation(actor.GetVerticalVelocity() != 0.f ? motions.jump :
                                actor.IsMoving() ? motions.run : motions.idle);
            return true;
        }, true, true});
        RegisterAction({"ToyKit.Jump", "ジャンプする", [motions](Character& actor, const ActionRequest&) {
            if (!actor.IsGrounded() || actor.GetVerticalVelocity() != 0.f || actor.IsPlayingAnimationOnce()) return false;
            actor.Jump();
            actor.PlayAnimation(motions.jump);
            return true;
        }, true});
    }
    conditions.emplace("ToyKit.AfterDelay", [](const Observation& info) { return info.elapsed >= info.delay; });
    const int idle = data.role == character::CharacterRole::Player ? data.player.motions.idle : data.motions.idle;
    RegisterAction({"ToyKit.Idle", "待機モーションを再生する", [idle](Character& actor, const ActionRequest&) {
        actor.PlayAnimation(idle);
        return true;
    }});
    RegisterAction({"ToyKit.FaceTarget", "対象の方向を向く", [](Character& actor, const ActionRequest& request) {
        if (!request.target || !request.target->IsActive()) return false;
        FaceTowardPointXZ(actor, request.target->GetPosition());
        return true;
    }});
    const int walk = data.role == character::CharacterRole::Player ? data.player.motions.run : data.motions.wander;
    RegisterAction({"ToyKit.WalkToOffset", "配置位置からの相対座標へ歩く (Tick)",
        [walk, idle](Character& actor, const ActionRequest& r) {
            const auto& p = r.offset;
            if (!(r.dt > 0 && p.speed > 0) || !std::isfinite(p.x) || !std::isfinite(p.z) ||
                !std::isfinite(p.speed) || actor.IsPlayingAnimationOnce()) return false;
            const bool arrived = actor.WalkToward(r.home + Vector3(p.x, 0, p.z), p.speed, r.dt);
            actor.PlayAnimation(arrived ? idle : walk);
            return true;
        }, false, false, {}, true});
    struct IdleBehavior final : Behavior
    {
        void Lifecycle(BehaviorContext& ctx, Phase phase) override
        {
            if (phase == Phase::Enter || phase == Phase::Resume) ctx.Request("ToyKit.Idle");
        }
    };
    behaviors.emplace("ToyKit.Idle", CharacterRegistry::BehaviorSpec{{"ToyKit.Idle"}, [](const auto&) {
        return std::make_unique<IdleBehavior>();
    }, {}, {{"delay", 3.f}}});
}

CharacterRuntime::CharacterRuntime(Application* app, const character::CharacterData& data,
                                   const AgentPlacement& placement, Prefab* target, CharacterRegistry registry, const StateGraph* draft)
    : body(app, data.role == character::CharacterRole::Player ? character::MakePlayerDesc(data)
                                                             : character::MakeNPCDesc(data)),
      context{body, target ? target->GetTargetHandle() : TargetHandle{}, controller}
{
    if (registry.offline) throw std::invalid_argument("Game implementation not linked");
    actorId = data.id;
    context.home = placement.position;
    body.SetPosition(placement.position);
    body.SetRotation(placement.rotation);
    if (placement.scale) body.SetScale(*placement.scale);
    context.onResult = std::move(registry.onResult);
    registry.Standard(data);
    if (data.role == character::CharacterRole::Player)
    {
        body.PlayAnimation(data.player.motions.idle);
        body.UseBehaviorMovement();
    }
    const auto path = app->GetAssetManager()->ResolvePath(toy::Mount::Studio,
        "StateGraphs/" + data.stateGraph + ".json");
    try
    {
        StateGraph loaded;
        if (!draft) loaded = ReadDefinition(path);
        const auto& definition = draft ? *draft : loaded;
        registry.Validate(data, definition);
        for (const auto& id : data.actions)
        {
            auto spec = registry.actions.at(id);
            if (!spec.service.empty()) spec.handler = registry.services[spec.service];
            controller.actions.emplace(id, std::move(spec));
        }
        std::set<std::string> ids;
        for (const auto& row : definition.states)
        {
            ids.insert(row.id);
            const auto& spec = registry.behaviors.at(row.behavior);
            auto& binding = bindings[row.id];
            binding = {spec.requiredActions, spec.defaults};
            for (const auto& [key, value] : row.parameters) binding.args[key] = value;
            auto behavior = registry.Create(row, actorId);
            if (!behavior) throw std::runtime_error("Cannot create " + row.behavior);
            if (auto error = behavior->PrepareEnter(); !error.empty()) throw std::runtime_error(row.id + ": " + error);
            behaviors.emplace(row.id, std::move(behavior));
        }
        for (const auto& row : definition.transitions)
            agent.rules.push_back({row.from, registry.conditions.at(row.condition), {row.operation, row.to, row.condition}});
        machine.Start(definition.initial, std::move(ids), [this](const auto& id, Phase phase) {
            Select(id);
            behaviors.at(id)->Lifecycle(context, phase);
        });
    }
    catch (const std::exception& e)
    {
        throw std::runtime_error(data.id + " " + path.string() + ": " + e.what());
    }
}

void CharacterRuntime::Select(const std::string& id)
{
    const auto& binding = bindings.at(id);
    context.allowed = binding.actions;
    context.parameters = binding.args;
    context.elapsed = machine.Elapsed();
}

Behavior* CharacterRuntime::GetBehavior() { return machine.Depth() ? behaviors.at(machine.Current()).get() : nullptr; }
const Behavior* CharacterRuntime::GetBehavior() const { return machine.Depth() ? behaviors.at(machine.Current()).get() : nullptr; }

void CharacterRuntime::Advance(float dt, bool runAgent)
{
    if (!machine.Depth() || !body.IsActive() || dt <= 0) return;
    std::optional<Transition> request;
    if (runAgent)
    {
        const auto delay = context.parameters.find("delay");
        request = agent.Decide(machine.Current(), {body, context.target.Resolve(), machine.Elapsed(),
                               delay == context.parameters.end() ? 3.f : delay->second});
    }
    if (pending && (!request || request->operation != Operation::Reset)) request = std::move(pending);
    pending.reset();
    if (request) reason = machine.Apply(*request) ? request->reason : "Transition rejected: " + request->reason;
    context.dt = dt;
    GetBehavior()->Tick(context, dt);
    context.dt = 0;
    machine.Advance(dt);
    context.elapsed = machine.Elapsed();
}

void CharacterRuntime::ReloadScripts(const CharacterRegistry& registry, const StateGraph& definition)
{
    // Stage every script before replacing any instance. Suspended states keep
    // their original instance until a fresh test to preserve resume semantics.
    if (machine.Depth() != 1) throw std::runtime_error("Resume before reloading scripts");
    std::map<std::string, std::unique_ptr<Behavior>> prepared;
    for (const auto& row : definition.states)
    {
        if (row.implementation != "Lua") continue;
        auto next = registry.Create(row, actorId);
        if (!next) throw std::runtime_error(row.id + ": cannot create " + row.behavior);
        if (auto error = next->PrepareEnter(); !error.empty()) throw std::runtime_error(row.id + ": " + error);
        prepared.emplace(row.id, std::move(next));
    }
    for (auto& [id, next] : prepared)
    {
        auto& current = behaviors.at(id);
        if (machine.Current() == id) current->Lifecycle(context, Phase::Exit);
        current = std::move(next);
        if (machine.Current() == id) current->Lifecycle(context, Phase::Enter);
    }
}

void CharacterRuntime::ProcessInput(const InputState& input)
{
    if (machine.Depth() && body.IsActive()) GetBehavior()->Input(context, input);
}
} // namespace toy::kit::runtime
