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

ActionResult ActionController::Request(Character& body, const ActionRequest& request) const
{
    const auto it = actions.find(request.id);
    if (it == actions.end()) return ActionResult::Unavailable;
    if (!body.IsActive() || body.IsDefeated() || !body.IsMovable() || body.IsHitStopping())
        return ActionResult::Rejected;
    return it->second(body, request) ? ActionResult::Started : ActionResult::Rejected;
}

void CharacterRegistry::Standard(const character::CharacterData& data)
{
    if (data.role == character::CharacterRole::Player)
    {
        const auto motions = data.player.motions;
        actions.emplace("ToyKit.Move", [motions](Character& actor, const ActionRequest& request) {
            if (!request.input || actor.IsPlayingAnimationOnce()) return false;
            actor.ApplyMovementInput(*request.input);
            actor.PlayAnimation(actor.GetVerticalVelocity() != 0.f ? motions.jump :
                                actor.IsMoving() ? motions.run : motions.idle);
            return true;
        });
        actions.emplace("ToyKit.Jump", [motions](Character& actor, const ActionRequest&) {
            if (actor.GetVerticalVelocity() != 0.f || actor.IsPlayingAnimationOnce()) return false;
            actor.Jump();
            actor.PlayAnimation(motions.jump);
            return true;
        });
    }
    const int idle = data.role == character::CharacterRole::Player ? data.player.motions.idle : data.motions.idle;
    actions.emplace("ToyKit.Idle", [idle](Character& actor, const ActionRequest&) {
        actor.PlayAnimation(idle);
        return true;
    });
    actions.emplace("ToyKit.FaceTarget", [](Character& actor, const ActionRequest& request) {
        if (!request.target || !request.target->IsActive()) return false;
        FaceTowardPointXZ(actor, request.target->GetPosition());
        return true;
    });
    struct IdleBehavior final : Behavior
    {
        void Lifecycle(BehaviorContext& ctx, Phase phase) override
        {
            if (phase == Phase::Enter || phase == Phase::Resume) ctx.Request("ToyKit.Idle");
        }
    };
    behaviors.emplace("ToyKit.Idle", CharacterRegistry::BehaviorSpec{{"ToyKit.Idle"}, [](const auto&) {
        return std::make_unique<IdleBehavior>();
    }});
}

CharacterRuntime::CharacterRuntime(Application* app, const character::CharacterData& data,
                                   const AgentPlacement& placement, Prefab* target, CharacterRegistry registry, const StateGraph* draft)
    : body(app, data.role == character::CharacterRole::Player ? character::MakePlayerDesc(data)
                                                             : character::MakeNPCDesc(data)),
      context{body, target ? target->GetTargetHandle() : TargetHandle{}, controller}
{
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
        for (const auto& id : data.actions) controller.actions.emplace(id, registry.actions.at(id));
        std::set<std::string> ids;
        for (const auto& row : definition.states)
        {
            ids.insert(row.id);
            auto behavior = registry.behaviors.at(row.behavior).create(row.parameters);
            if (!behavior) throw std::runtime_error("Cannot create " + row.behavior);
            if (auto error = behavior->PrepareEnter(); !error.empty()) throw std::runtime_error(row.id + ": " + error);
            behaviors.emplace(row.id, std::move(behavior));
        }
        for (const auto& row : definition.transitions)
            agent.rules.push_back({row.from, registry.conditions.at(row.condition), {row.operation, row.to, row.condition}});
        machine.Start(definition.initial, std::move(ids), [this](const auto& id, Phase phase) {
            context.elapsed = machine.Elapsed();
            behaviors.at(id)->Lifecycle(context, phase);
        });
    }
    catch (const std::exception& e)
    {
        throw std::runtime_error(data.id + " " + path.string() + ": " + e.what());
    }
}

Behavior* CharacterRuntime::GetBehavior() { return machine.Depth() ? behaviors.at(machine.Current()).get() : nullptr; }
const Behavior* CharacterRuntime::GetBehavior() const { return machine.Depth() ? behaviors.at(machine.Current()).get() : nullptr; }

void CharacterRuntime::Update(float dt)
{
    if (!machine.Depth() || !body.IsActive() || dt <= 0) return;
    auto request = agent.Decide(machine.Current(), {body, context.target.Resolve(), machine.Elapsed()});
    if (pending && (!request || request->operation != Operation::Reset)) request = std::move(pending);
    pending.reset();
    if (request && machine.Apply(*request)) reason = request->reason;
    GetBehavior()->Tick(context, dt);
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
        const auto& spec = registry.behaviors.at(row.behavior);
        if (spec.script.empty()) continue;
        auto next = spec.create(row.parameters);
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
