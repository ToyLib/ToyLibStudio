#include "KitCharacter/CharacterRuntime.h"
#include "../CharacterProfile.h"
#include "KitStudio/StudioPaths.h"
#include "Utils/JsonHelper.h"
#include <fstream>
#include "Utils/Log.h"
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

void CharacterRegistry::RegisterAction(ActionSpec spec)
{
    const auto id = spec.id;
    if (id.find('.') == std::string::npos || id.starts_with('.') || id.ends_with('.') ||
        spec.description.empty() || (!spec.Executable() && !spec.catalogOngoing && spec.service.empty()) ||
        (spec.Ongoing() && (spec.handler || !spec.service.empty())) ||
        spec.policy.channels.contains("") || !std::isfinite(spec.policy.duration) || spec.policy.duration < 0 ||
        !actions.emplace(id, std::move(spec)).second)
        throw std::invalid_argument("Invalid or duplicate Action " + id);
}

void CharacterRegistry::Standard(const character::CharacterData& data)
{
    if (standardInstalled) return;
    standardInstalled = true;
    if (data.role == character::CharacterRole::Enemy || data.role == character::CharacterRole::Companion) CombatActions(data);
    if (data.role == character::CharacterRole::Player)
    {
        const auto motions = data.player.motions;
        RegisterAction({"ToyKit.Move", "入力で移動する", [motions](Character& actor, const ActionRequest& request) {
            if (!request.input || actor.IsPlayingAnimationOnce()) return false;
            actor.ApplyMovementInput(*request.input);
            actor.PlayAnimation(actor.GetVerticalVelocity() != 0.f ? motions.jump :
                                actor.IsMoving() ? (actor.IsTargetLocked() ? motions.lockOnMove : motions.run) : motions.idle);
            return true;
        }, true, true, {}, false, {{"Movement"}}});
        RegisterAction({"ToyKit.Jump", "ジャンプする", [motions](Character& actor, const ActionRequest&) {
            if (!actor.IsGrounded() || actor.GetVerticalVelocity() != 0.f || actor.IsPlayingAnimationOnce()) return false;
            actor.Jump();
            actor.PlayAnimation(motions.jump);
            return true;
        }, true, false, {}, false, {{"Movement"}}});
    }
    conditions.emplace("ToyKit.Defeated", [](const Observation& o) { return o.body.IsDefeated(); });
    conditions.emplace("ToyKit.Dialogue", [](const Observation& o) { return o.dialogue; });
    conditions.emplace("ToyKit.DialogueEnded", [](const Observation& o) { return !o.dialogue; });
    behaviors.emplace("ToyKit.Inactive", BehaviorSpec{{}, [](const auto&) { return std::make_unique<Behavior>(); }});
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
    RegisterAction({"ToyKit.Patrol", "配置した経路を巡回する", {}, false, false, "Patrol"});
    RegisterAction({"ToyKit.Flee", "対象に背を向けて逃げる", [clip = data.motions.flee]
        (Character& actor, const ActionRequest& r) {
            if (!r.target || r.dt <= 0) return false;
            const auto direction = DirectionAwayFromPointXZ(actor, r.target->GetPosition());
            FaceDirectionXZ(actor, direction);
            MoveInDirectionXZ(actor, direction, r.State().fleeSpeed, r.dt);
            actor.PlayAnimation(clip);
            return true;
        }, false, false, {}, false, {{"Movement"}}});
    const int walk = data.role == character::CharacterRole::Player ? data.player.motions.run : data.motions.wander;
    RegisterAction({"ToyKit.WalkToOffset", "配置位置からの相対座標へ歩く (Tick)",
        [walk, idle](Character& actor, const ActionRequest& r) {
            const auto& p = r.offset;
            if (!(r.dt > 0 && p.speed > 0) || !std::isfinite(p.x) || !std::isfinite(p.z) ||
                !std::isfinite(p.speed) || actor.IsPlayingAnimationOnce()) return false;
            const bool arrived = actor.WalkToward(r.home + Vector3(p.x, 0, p.z), p.speed, r.dt);
            actor.PlayAnimation(arrived ? idle : walk);
            return true;
        }, false, false, {}, true, {{"Movement"}}});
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
    struct Patrol final : Behavior
    {
        void Tick(BehaviorContext& ctx, float) override
        {
            ctx.Request(ctx.traits.at("hasPatrol") ? "ToyKit.Patrol" : "ToyKit.Idle");
        }
    };
    behaviors.emplace("ToyKit.Patrol", BehaviorSpec{{"ToyKit.Idle", "ToyKit.Patrol"},
        [](const auto&) { return std::make_unique<Patrol>(); }});
    for (const auto* id : {"ToyKit.Idle", "ToyKit.Inactive", "ToyKit.Patrol"})
        behaviors.at(id).preset = true;
}

CharacterRuntime::CharacterRuntime(Application* app, const character::CharacterData& data,
                                   const AgentPlacement& placement, Prefab* target, CharacterRegistry registry, const StateGraph* draft, character::EnemyTargeting targeting)
    : body(app, data.role == character::CharacterRole::Companion ? character::MakeCompanionDesc(data)
                : data.role == character::CharacterRole::Player ? character::MakePlayerDesc(data)
                                                             : data.role == character::CharacterRole::Enemy
                                                                 ? character::MakeEnemyDesc(data, targeting)
                                                                 : character::MakeNPCDesc(data)),
      context{body, target ? target->GetTargetHandle() : TargetHandle{}, controller}
{
    actorId = data.id;
    body.OnDamaged().Connect([this](const DamageEvent& e) {
        controller.Damaged(body, e.remainingHp == 0);
    });
    context.traits["hasPatrol"] = registry.services.contains("Patrol") ? 1.f : 0.f;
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
        character::BindPlayerCamera(app, body);
    }
    const auto path = app->GetAssetManager()->ResolvePath(toy::Mount::Studio,
        "StateGraphs/" + data.stateGraph + ".json");
    try
    {
        StateGraph loaded;
        if (!draft && registry.definitions) draft = &registry.definitions->Graph(path);
        if (!draft) loaded = ReadDefinition(path);
        const auto& definition = draft ? *draft : loaded;
        registry.Validate(data, definition);
        settings = definition.agent;
        if (auto reason = registry.UnlinkedDependency(definition); !reason.empty())
            throw std::invalid_argument(reason);
        if (data.role == character::CharacterRole::Enemy || data.role == character::CharacterRole::Companion)
            ConfigureCombat(data, targeting, target, data.role == character::CharacterRole::Companion
                ? registry.CompanionDistances(definition) : character::CompanionDesc{});
        for (const auto& bind : registry.binders)
        {
            auto resident = bind(registry, app, body, data);
            if (resident.update) residents.push_back(std::move(resident));
        }
        for (const auto& [id, users] : registry.CollectActionUsers(definition))
        {
            auto spec = registry.actions.at(id);
            if (spec.catalogOngoing && !spec.create)
                throw std::invalid_argument("Unbound Action " + id);
            if (!spec.service.empty()) spec.handler = registry.services[spec.service];
            controller.actions.emplace(id, std::move(spec));
        }
        std::set<std::string> ids;
        for (const auto& row : definition.states)
        {
            if ((registry.behaviors.at(row.behavior).parameterSchema == "ToyKit.Preset.Patrol" || row.behavior == "ToyKit.Patrol") &&
                !registry.services.contains("Patrol"))
                toy::LogWarn("Patrol: %s/%s has no route, using Idle", actorId.c_str(), row.id.c_str());
            ids.insert(row.id);
            const auto& spec = registry.behaviors.at(row.behavior);
            auto& binding = bindings[row.id];
            binding = {spec.requiredActions, registry.ResolveParameters(row), registry.StateParameters(row).parameterSchema};
            auto behavior = registry.Create(row, actorId);
            if (!behavior) throw std::runtime_error("Cannot create " + row.behavior);
            if (auto error = behavior->PrepareEnter(); !error.empty()) throw std::runtime_error(row.id + ": " + error);
            behaviors.emplace(row.id, std::move(behavior));
        }
        for (const auto& row : definition.transitions)
            agent.rules.push_back({row.from, registry.conditions.at(row.condition), {row.operation, row.to, row.condition}});
        machine.Start(definition.initial, std::move(ids), [this](const auto& id, Phase phase) {
            Select(id);
            if (phase == Phase::Resume) controller.Resume(id);
            behaviors.at(id)->Lifecycle(context, phase);
            if (phase == Phase::Exit) controller.Leave(body, id, false, exitReason);
            if (phase == Phase::Suspend) controller.Leave(body, id, true, "Suspend");
        });
    }
    catch (const std::exception& e)
    {
        throw std::runtime_error(data.id + " " + path.string() + ": " + e.what());
    }
}

void CharacterRuntime::Stop()
{
    exitReason = "Stop";
    machine.Stop();
    controller.Stop(body, "Stop");
}

void CharacterRuntime::Select(const std::string& id)
{
    const auto& binding = bindings.at(id);
    context.owner = id;
    context.allowed = binding.actions;
    context.parameters = binding.args;
    auto& tuning = context.tuning;
    tuning = {};
    tuning.disengageDistance = settings.detectionDistance;
    if (binding.schema == "ToyKit.Battle")
    {
        for (const auto& p : character::CombatParameters)
            tuning.combat.*p.member = binding.args.at(p.key);
        tuning.combat.approachOnAttack = binding.args.at("approachOnAttack") != 0;
        tuning.combat.maxApproach = binding.args.at("maxApproach");
        tuning.disengageDistance = binding.args.at("disengageDistance");
    }
    else if (binding.schema == "ToyKit.Flee") tuning.fleeSpeed = binding.args.at("moveSpeed");
    else if (binding.schema == "ToyKit.Preset.FollowLeader") tuning.followSpeed = binding.args.at("followSpeed");
    if (sense)
    {
        const auto* target = context.target.Resolve();
        context.traits["meleeReach"] = target
            ? tuning.combat.AttackStartRange(body.MeleeReach(target->GetBodyCollider())) : 0.f;
    }
    context.elapsed = machine.Elapsed();
}

Behavior* CharacterRuntime::GetBehavior() { return machine.Depth() ? behaviors.at(machine.Current()).get() : nullptr; }
const Behavior* CharacterRuntime::GetBehavior() const { return machine.Depth() ? behaviors.at(machine.Current()).get() : nullptr; }

void CharacterRuntime::SetDialogue(bool playing)
{
    if (dialogue == playing) return;
    dialogue = playing;
    // UI can pause simulation before the next Advance.
    if (!machine.Depth() || body.IsDefeated()) return;
    const auto event = playing ? "ToyKit.Dialogue" : "ToyKit.DialogueEnded";
    for (const auto& rule : agent.rules)
    {
        if (rule.request.reason != event || (rule.from != "*" && rule.from != machine.Current())) continue;
        if (machine.Apply(rule.request))
        {
            reason = event;
            pending.reset();
            body.ApplyMovementInput({});
        }
        break;
    }
}

void CharacterRuntime::UpdateResidents(float dt)
{
    for (const auto& resident : residents) resident.update(dt);
}

void CharacterRuntime::Advance(float dt, bool runAgent)
{
    if (!machine.Depth() || dt <= 0) return;
    if (!body.IsActive()) { controller.Stop(body, "Inactive"); return; }
    // A lethal hit ends the actions but must not suppress the Agent's death Reset.
    if (body.IsDefeated()) controller.Stop(body, "Death");
    if (sense && !body.IsDefeated())
    {
        if (!body.IsMovable() || body.IsPlayingAnimationOnce()) return;
        TOY_PROFILE_SCOPE(sense);
        sense(dt);
    }
    std::optional<Transition> request;
    if (runAgent)
    {
        TOY_PROFILE_SCOPE(decide);
        const auto delay = context.parameters.find("delay");
        request = agent.Decide(machine.Current(), {body, context.target.Resolve(), machine.Elapsed(),
                               delay == context.parameters.end() ? 3.f : delay->second, dialogue, !controller.Active().empty(), attacked, context.home,
                               settings.detectionDistance, context.tuning.disengageDistance});
        attacked = false;
    }
    if (pending && (!request || request->operation != Operation::Reset)) request = std::move(pending);
    pending.reset();
    if (body.IsDefeated() && (!request || request->operation != Operation::Reset))
    {
        UpdateResidents(dt);
        return;
    }
    if (request)
    {
        TOY_PROFILE_SCOPE(transition);
        exitReason = request->operation == Operation::Reset ? "Reset" : "Exit";
        reason = machine.Apply(*request) ? request->reason : "Transition rejected: " + request->reason;
        exitReason = "Exit";
    }
    if (body.IsDefeated()) { UpdateResidents(dt); return; }
    controller.Flush(context);
    context.dt = dt;
    {
        TOY_PROFILE_SCOPE(behavior);
        GetBehavior()->Tick(context, dt);
    }
    context.dt = 0;
    {
        TOY_PROFILE_SCOPE(actionUpdate);
        controller.Update(body, dt);
    }
    UpdateResidents(dt);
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
        if (!std::ranges::is_permutation(bindings.at(row.id).actions, registry.behaviors.at(row.behavior).requiredActions))
            throw std::runtime_error(row.id + ": Actions changed. Stop and Play to rebuild the character.");
        auto next = registry.Create(row, actorId);
        if (!next) throw std::runtime_error(row.id + ": cannot create " + row.behavior);
        if (auto error = next->PrepareEnter(); !error.empty()) throw std::runtime_error(row.id + ": " + error);
        prepared.emplace(row.id, std::move(next));
    }
    for (auto& [id, next] : prepared)
    {
        auto& current = behaviors.at(id);
        if (machine.Current() == id) current->Lifecycle(context, Phase::Exit);
        controller.Leave(body, id, false, "Reload");
        current = std::move(next);
        if (machine.Current() == id) current->Lifecycle(context, Phase::Enter);
    }
}

void CharacterRuntime::ProcessInput(const InputState& input)
{
    if (!dialogue && machine.Depth() && body.IsActive() && !body.IsDefeated()) GetBehavior()->Input(context, input);
}
} // namespace toy::kit::runtime
