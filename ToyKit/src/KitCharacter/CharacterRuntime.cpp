#include "KitEvent/StandardEvents.h"
#include "KitCharacter/CharacterRuntime.h"
#include "../CharacterProfile.h"
#include "KitCore/DefinitionPaths.h"
#include "Utils/Log.h"
#include "Input/InputSystem.h"
#include <algorithm>

namespace toy::kit::runtime {

void CharacterStateMachine::Start(std::string initial, std::set<std::string> ids, Notify callback)
{
    if (!frames.empty() || !ids.contains(initial))
    {
        throw std::invalid_argument("Invalid initial state: " + initial);
    }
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
    if (frames.empty())
    {
        return false;
    }
    if (t.operation == Operation::Pop)
    {
        if (frames.size() == 1)
        {
            return false;
        }
        notify(Current(), Phase::Exit);
        frames.pop_back();
        notify(Current(), Phase::Resume);
        return true;
    }
    if (!states.contains(t.to))
    {
        return false;
    }
    if (t.operation == Operation::Reset)
    {
        Stop();
    }
    else
    {
        if (std::ranges::any_of(frames, [&](const Frame& f) { return f.id == t.to; }))
        {
            return false;
        }
        if (t.operation == Operation::Push)
        {
            notify(Current(), Phase::Suspend);
        }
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
    {
        for (const auto& r : rules)
        {
            if ((r.request.operation == Operation::Reset) == reset &&
                (r.from == "*" || r.from == current) && r.request.to != current && r.when(info))
            {
                return r.request;
            }
        }
    }
    return {};
}

namespace {
CharacterCreateInfo RuntimeBody(const CharacterDesc& data, character::EnemyTargeting targeting)
{
    switch (data.role)
    {
    case CharacterRole::Player:
        return character::MakePlayerCreateInfo(data);
    case CharacterRole::NPC:
        return character::MakeNPCCreateInfo(data);
    case CharacterRole::Enemy:
        return character::MakeEnemyCreateInfo(data, targeting);
    case CharacterRole::Companion:
        return character::MakeCompanionCreateInfo(data);
    case CharacterRole::None:
        throw std::invalid_argument("Character runtime requires a role");
    }
    throw std::invalid_argument("Invalid character role");
}
} // namespace

// 個体ごとに依存アクションと振る舞いを解決し、ライフサイクル通知を接続してから初期状態に入る。
CharacterRuntime::CharacterRuntime(Application* app, const CharacterDesc& data,
                                   const AgentPlacement& placement, Prefab* target, CharacterRegistry registry, const StateGraph* draft, character::EnemyTargeting targeting)
    : body(app, RuntimeBody(data, targeting)),
      context{body, target ? target->GetTargetHandle() : TargetHandle{}, controller}
{
    actorId = data.id;
    readResource = registry.readResource;
    body.BindStatus(registry.status);
    body.OnDamaged().Connect([this](const DamageEvent&) {
        controller.Damaged(body, body.IsDefeated());
    });
    context.traits["hasPatrol"] = registry.services.contains("Patrol") ? 1.f : 0.f;
    context.home = placement.position;
    body.SetPosition(placement.position);
    body.SetRotation(placement.rotation);
    if (placement.scale)
    {
        body.SetScale(*placement.scale);
    }
    context.onResult = std::move(registry.onResult);
    registry.Standard(data);
    if (data.role == CharacterRole::Player)
    {
        body.PlayAnimation(data.ResolvePlayerMotions().idle);
        body.UseBehaviorMovement();
        character::BindPlayerCamera(app, body);
    }
    const auto id = registry.GraphId(data);
    const auto source = registry.nativeGraphs.find(id);
    const auto* native = source == registry.nativeGraphs.end() ? nullptr : &source->second;
    if (native && !character::ValidId(data.id))
    {
        throw std::invalid_argument("Invalid character ID");
    }
    std::filesystem::path path;
    try
    {
        CharacterDefinitions local;
        auto& definitions = registry.definitions ? *registry.definitions : local;
        const auto& assets = *app->GetAssetManager();
        const auto* selected = draft;
        if (!selected && DefinitionPaths::IsManaged(assets))
        {
            path = DefinitionPaths(assets).Resolve(native ? DefinitionPaths::Override(data.id)
                                                         : DefinitionPaths::Graph(id));
            selected = &definitions.Graph(path, native);
        }
        if (!selected && !native)
        {
            throw std::invalid_argument("Missing definitions mount for StateGraph " + id);
        }
        const auto& definition = selected ? *selected : *native;
        registry.Validate(data, definition);
        settings = definition.agent;
        if (auto reason = registry.UnlinkedDependency(definition); !reason.empty())
        {
            throw std::invalid_argument(reason);
        }
        if (data.role == CharacterRole::Enemy || data.role == CharacterRole::Companion)
        {
            ConfigureCombat(data, targeting, target, data.role == CharacterRole::Companion
                ? registry.CompanionDistances(definition) : character::CompanionDesc{});
        }
        for (const auto& bind : registry.binders)
        {
            auto resident = bind(registry, app, body, data);
            if (resident.update)
            {
                residents.push_back(std::move(resident));
            }
        }
        for (const auto& [id, users] : registry.CollectActionUsers(definition))
        {
            auto spec = registry.actions.at(id);
            if (spec.catalogOngoing && !spec.create)
            {
                throw std::invalid_argument("Unbound Action " + id);
            }
            if (!spec.service.empty())
            {
                spec.handler = registry.services[spec.service];
            }
            controller.actions.emplace(id, std::move(spec));
        }
        std::set<std::string> ids;
        for (const auto& row : definition.states)
        {
            if ((registry.behaviors.at(row.behavior).parameterSchema == "ToyKit.Preset.Patrol" || row.behavior == "ToyKit.Patrol") &&
                !registry.services.contains("Patrol"))
            {
                toy::LogWarn("Patrol: %s/%s has no route, using Idle", actorId.c_str(), row.id.c_str());
            }
            ids.insert(row.id);
            const auto& spec = registry.behaviors.at(row.behavior);
            auto& binding = bindings[row.id];
            binding = {spec.requiredActions, registry.ResolveParameters(row), registry.StateParameters(row).parameterSchema};
            auto behavior = registry.Create(row, actorId);
            if (!behavior)
            {
                throw std::runtime_error("Cannot create " + row.behavior);
            }
            if (auto error = behavior->PrepareEnter(); !error.empty())
            {
                throw std::runtime_error(row.id + ": " + error);
            }
            behaviors.emplace(row.id, std::move(behavior));
        }
        for (const auto& row : definition.transitions)
        {
            Condition when;
            if (row.IsEvent())
            {
                eventReferences.push_back(row.name);
                when = [name = eventReferences.back()](const Observation& info) {
                    return info.events && info.events->contains(name);
                };
            }
            else
            {
                when = registry.conditions.at(row.name);
            }
            agent.rules.push_back({row.from, std::move(when), {row.operation, row.to, row.name}});
        }
        // 初回 Enter は生成関数が個体をシーンへ渡す前に走る。
        context.emitSignal = [this](EventEmissionDesc emission) {
            EmitSignal(std::move(emission));
        };
        machine.Start(definition.initial, std::move(ids), [this](const auto& id, Phase phase) {
            Select(id);
            if (phase == Phase::Resume)
            {
                controller.Resume(id);
            }
            behaviors.at(id)->Lifecycle(context, phase);
            if (phase == Phase::Exit || phase == Phase::Suspend)
            {
                context.events.clear();
            }
            if (phase == Phase::Exit)
            {
                controller.Leave(body, id, false, exitReason);
            }
            if (phase == Phase::Suspend)
            {
                controller.Leave(body, id, true, "Suspend");
            }
        });
        starting = false;
    }
    catch (const std::exception& e)
    {
        throw std::runtime_error(data.id + " " + path.string() + ": " + e.what());
    }
}

void CharacterRuntime::EmitSignal(EventEmissionDesc emission)
{
    // 初回 Enter ではレジストリが未接続のため、発行時点の標的を保持する。
    PendingSignal signal{std::move(emission),{actorId,body.GetTargetHandle().InstanceId(),context.owner},0};
    if (!signal.emission.scope || signal.emission.scope == EventScope::Target)
    {
        const auto* locked = body.GetLockedTarget();
        signal.target = locked ? Prefab::TargetId(locked) : context.target.InstanceId();
    }
    if (auto bus = sceneEvents.lock(); bus && actorSlot.Connected())
        Send(*bus, std::move(signal));
    else if (starting)
        initialEvents.push_back(std::move(signal));
}

void CharacterRuntime::Send(EventBus& bus, PendingSignal signal)
{
    const auto& emission = signal.emission;
    const auto scope = emission.scope ? *emission.scope : bus.Registry().Get(emission.event).defaultScope;
    if (scope == EventScope::Target && !signal.target) return;
    bus.EmitSignal(std::move(signal.emission),std::move(signal.source),
                   scope == EventScope::Target ? signal.target : 0);
}

void CharacterRuntime::AttachEventBus(const std::shared_ptr<EventBus>& bus)
{
    if (!bus)
    {
        throw std::invalid_argument("Missing scene event bus");
    }
    const auto id = body.GetTargetHandle().InstanceId();
    for (const auto& name : eventReferences) bus->Registry().Get(name);
    sceneEvents = bus;
    actorSlot = bus->ConnectActor(id, [this](const Event& event) {
        if (event.scope == EventScope::Self && !event.source.state.empty() && event.source.state != context.owner) return;
        const bool pendingExit = event.name == Events::Character::ExitRequested &&
                                 body.GetLifecycleState() == LifecycleState::Spawning;
        if ((body.IsActive() || pendingExit) && !body.IsDefeated() && machine.Depth())
        {
            context.events.insert(event.name);
        }
    });
    for (auto& event : initialEvents)
    {
        Send(*bus, std::move(event));
    }
    initialEvents.clear();
}

void CharacterRuntime::Stop()
{
    exitReason = "Stop";
    machine.Stop();
    controller.Stop(body, "Stop");
    actorSlot.Disconnect();
    sceneEvents.reset();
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
        {
            tuning.combat.*p.member = binding.args.at(p.key);
        }
        tuning.combat.approachOnAttack = binding.args.at("approachOnAttack") != 0;
        tuning.combat.maxApproach = binding.args.at("maxApproach");
        tuning.disengageDistance = binding.args.at("disengageDistance");
    }
    else if (binding.schema == "ToyKit.ExitStage")
    {
        for (const auto& p : character::ExitStageParameters) tuning.exitStage.*p.member = binding.args.at(p.key);
    }
    else if (binding.schema == "ToyKit.Flee" || binding.schema == "ToyKit.Preset.TimedFlee")
    {
        tuning.fleeSpeed = binding.args.at("moveSpeed");
    }
    else if (binding.schema == "ToyKit.Preset.FollowLeader")
    {
        tuning.followSpeed = binding.args.at("followSpeed");
    }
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
    if (dialogue == playing)
    {
        return;
    }
    dialogue = playing;
    // UI can pause simulation before the next Advance.
    if (!machine.Depth() || body.IsDefeated())
    {
        return;
    }
    const auto event = playing ? "ToyKit.Dialogue" : "ToyKit.DialogueEnded";
    for (const auto& rule : agent.rules)
    {
        if (rule.request.reason != event || (rule.from != "*" && rule.from != machine.Current()))
        {
            continue;
        }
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
    for (const auto& resident : residents)
    {
        resident.update(dt);
    }
}

// 観測と遷移の決定を先に済ませ、遷移後の振る舞いにこのフレームの時間を渡す。
void CharacterRuntime::Advance(float dt, bool runAgent)
{
    if (!machine.Depth() || dt <= 0)
    {
        return;
    }
    if (body.IsExiting())
    {
        controller.Update(body, dt);
        return;
    }
    if (!body.IsActive())
    {
        controller.Stop(body, "Inactive");
        return;
    }
    // A lethal hit ends the actions but must not suppress the Agent's death Reset.
    if (body.IsDefeated())
    {
        controller.Stop(body, "Death");
    }
    if (sense && !body.IsDefeated())
    {
        if ((!body.IsMovable() || body.IsPlayingAnimationOnce()) && !context.events.contains(Events::Character::ExitRequested))
        {
            // 新しい判断は待つが、攻撃の発動通知と常駐処理はこのフレームに進める。
            controller.Update(body, dt);
            UpdateResidents(dt);
            return;
        }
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
                               settings.detectionDistance, context.tuning.disengageDistance,
                               sense ? context.traits.at("meleeReach") : 0.f, regrouping, &context.events});
        context.events.clear();
        attacked = false;
    }
    // 通常は明示的な遷移要求を優先する。死亡時などに状態を積み直す Reset だけは上書きしない。
    if (pending && (!request || request->operation != Operation::Reset))
    {
        request = std::move(pending);
    }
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
    if (body.IsDefeated())
    {
        UpdateResidents(dt);
        return;
    }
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

// 全スクリプトを準備してから差し替える。中断中の状態に古い実行環境が残る場合は再読み込みを受け付けない。
void CharacterRuntime::ReloadScripts(const CharacterRegistry& registry, const StateGraph& definition)
{
    // Stage every script before replacing any instance. Suspended states keep
    // their original instance until a fresh test to preserve resume semantics.
    if (machine.Depth() != 1)
    {
        throw std::runtime_error("Resume before reloading scripts");
    }
    std::map<std::string, std::unique_ptr<Behavior>> prepared;
    for (const auto& row : definition.states)
    {
        if (row.implementation != "Lua")
        {
            continue;
        }
        if (!std::ranges::is_permutation(bindings.at(row.id).actions, registry.behaviors.at(row.behavior).requiredActions))
        {
            throw std::runtime_error(row.id + ": Actions changed. Stop and Play to rebuild the character.");
        }
        auto next = registry.Create(row, actorId);
        if (!next)
        {
            throw std::runtime_error(row.id + ": cannot create " + row.behavior);
        }
        if (auto error = next->PrepareEnter(); !error.empty())
        {
            throw std::runtime_error(row.id + ": " + error);
        }
        prepared.emplace(row.id, std::move(next));
    }
    for (auto& [id, next] : prepared)
    {
        auto& current = behaviors.at(id);
        if (machine.Current() == id)
        {
            current->Lifecycle(context, Phase::Exit);
        }
        controller.Leave(body, id, false, "Reload");
        current = std::move(next);
        if (machine.Current() == id)
        {
            current->Lifecycle(context, Phase::Enter);
        }
    }
}

void CharacterRuntime::ProcessInput(const InputState& input)
{
    if (!dialogue && machine.Depth() && body.IsActive() && !body.IsDefeated())
    {
        GetBehavior()->Input(context, input);
    }
}
} // namespace toy::kit::runtime
