#include "Behavior/FlightPhase.h"
#include "KitCharacter/Actions/AttackAction.h"
#include "KitEvent/StandardEvents.h"
#include "KitCharacter/CharacterRuntime.h"
#include "../CharacterProfile.h"
#include "Actions/GroundFollow.h"
#include "Actions/RegisterActions.h"
#include "Utils/Log.h"
#include "Input/InputSystem.h"
#include <algorithm>

namespace toy::kit::runtime {

namespace {

FlightPhase ReadFlightPhase(const GravityComponent& gravity)
{
    if (gravity.IsGrounded())
    {
        return FlightPhase::Grounded;
    }
    if (gravity.AtAltitude())
    {
        return FlightPhase::AtAltitude;
    }
    return gravity.IsAltitudeControlled() && !gravity.IsLanding()
        ? FlightPhase::Adjusting : FlightPhase::Descending;
}

enum class FlightEnd { Land, Release };

void EndFlight(GravityComponent& gravity, FlightEnd end)
{
    if (end == FlightEnd::Release)
    {
        gravity.StopAltitudeControl();
    }
    else if (gravity.IsAltitudeControlled() && !gravity.IsLanding())
    {
        gravity.BeginLanding();
    }
}

} // namespace

void CharacterStateMachine::Start(std::string initial, std::set<std::string> ids, Notify callback)
{
    if (!frames.empty() || !ids.contains(initial))
    {
        throw std::invalid_argument("Invalid initial state: " + initial);
    }
    states = std::move(ids);
    notify = std::move(callback);
    frames.push_back({std::move(initial)});
    notify(Current(), Phase::Enter, nullptr);
}

void CharacterStateMachine::Stop()
{
    while (!frames.empty())
    {
        notify(Current(), Phase::Exit, nullptr);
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
        notify(Current(), Phase::Exit, nullptr);
        frames.pop_back();
        notify(Current(), Phase::Resume, nullptr);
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
            notify(Current(), Phase::Suspend, nullptr);
        }
        else
        {
            notify(Current(), Phase::Exit, &t);
            frames.pop_back();
        }
    }
    frames.push_back({t.to});
    notify(Current(), Phase::Enter, nullptr);
    return true;
}

std::optional<Transition> RuleBasedAgent::Decide(const std::string& current, const Observation& info) const
{
    // 強制リセットを通常ルールより先に評価し、各グループ内では定義順を保つ。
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
CharacterRuntime::CharacterRuntime(Application* app, CharacterAsset asset,
                                   const AgentPlacement& placement, Prefab* target, character::EnemyTargeting targeting)
    : body(app, RuntimeBody(asset.data, targeting)),
      context{body, target ? target->GetTargetHandle() : TargetHandle{}, controller}
{
    const auto& data = asset.data;
    auto& registry = asset.registry;
    const auto& definition = asset.graph;
    actorId = data.id;
    subscriptions = data.sceneSlots;
    body.OnDespawnStarted().Connect([this](const LifecycleEvent&) {
        sceneSlots.clear();
        context.events.clear();
    });
    if (data.role == CharacterRole::Player)
    {
        for (const auto& skill : data.ActionsOf<SkillDesc>())
        {
            skills.push_back(skill);
        }
        std::ranges::sort(skills, [](const SkillDesc& a, const SkillDesc& b) {
            return std::tie(a.sortOrder, a.id) < std::tie(b.sortOrder, b.id);
        });
    }
    body.BindStatus(registry.status);
    body.OnDamaged().Connect([this](const DamageEvent& event) {
        controller.Damaged(body, body.IsDefeated(), event.guarded);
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
    if (data.role == CharacterRole::Player)
    {
        body.PlayAnimation(data.ResolveMotions().idle);
        body.UseBehaviorMovement();
        character::BindPlayerCamera(app, body, data.ResolvePlayer());
    }
    settings = definition.agent;
    mFlyingCompanion = data.role == CharacterRole::Companion && data.flight.has_value();
    if (data.role == CharacterRole::Enemy || data.role == CharacterRole::Companion)
    {
        ConfigureCombat(data, targeting, target, data.role == CharacterRole::Companion
            ? registry.CompanionDistances(definition) : character::CompanionDesc{});
    }
    if (data.flight && body.Gravity())
    {
        context.traits["flight"] = static_cast<float>(ReadFlightPhase(*body.Gravity()));
        body.OnDamaged().Connect([this](const DamageEvent&)
        {
            EndFlight(*body.Gravity(), body.IsDefeated() ? FlightEnd::Release : FlightEnd::Land);
        });
        body.OnDespawnStarted().Connect([this](const auto&)
        {
            EndFlight(*body.Gravity(), FlightEnd::Release);
        });
        const auto support = mFlyingCompanion
            ? body.mCollider->GetFlags() & (C_WALL | C_GROUND) : 0u;
        residents.push_back({{}, [this, support, land = data.ResolveMotions().land](float)
        {
            auto* gravity = body.Gravity();
            if (support)
            {
                // 空中の仲間を壁や床にせず、地形との衝突・索敵・被弾は維持する。
                const auto flags = body.mCollider->GetFlags();
                const auto next = gravity->IsGrounded() ? flags | support : flags & ~support;
                if (flags != next)
                {
                    body.mCollider->SetFlags(next);
                }
            }
            if (gravity->IsLanding() && body.IsMovable() && !body.IsPlayingAnimationOnce())
            {
                body.PlayAnimation(land);
            }
        }});
    }
    for (const auto& bind : registry.binders)
    {
        auto resident = bind(registry, app, body, data);
        if (resident.update)
        {
            residents.push_back(std::move(resident));
        }
    }
    auto usersByAction = registry.CollectActionUsers(definition);
    // 別名の利用も照準・追従の依存解決に含める。公開する ID は Behavior の宣言に限定する。
    const auto requested = usersByAction;
    for (const auto& ref : data.ActionsOf<PresetActionDesc>())
    {
        if (const auto it = requested.find(ref.id); it != requested.end())
        {
            auto& users = usersByAction[registry.presets.at(ref.preset)];
            users.insert(users.end(), it->second.begin(), it->second.end());
        }
    }
    if (data.FindAction<ProjectileAttackDesc>())
    {
        context.traits["airborneAttack"] = data.FindAction<ProjectileAttackDesc>()->airborne ? 1.f : 0.f;
        if (usersByAction.contains("ToyKit.BeginAim"))
        {
            residents.push_back(BindAimActions(registry, *app, body, data, usersByAction));
        }
    }
    if (registry.groundFollowOffset && data.role == CharacterRole::Companion)
    {
        mGroundFollow = std::make_shared<GroundFollow>(*registry.groundFollowOffset, data.ResolveMotions().chase, data.ResolveMotions().idle);
        auto& follow = registry.actions.at("ToyKit.FollowLeader").handler;
        follow = [route = mGroundFollow, flight = mFlyingCompanion, direct = std::move(follow)](
            auto& actor, const auto& request)
        {
            // 飛行中は高度追従を維持し、双方の接地中だけ地上経路を使う。
            if (flight && (!actor.IsGrounded() || !route->HasGroundLeader()))
            {
                return direct(actor, request);
            }
            return route->Move(actor, request);
        };
    }
    // プレイヤーは PlayerSkills の共有プールを使用する。仲間は個体ごとに生成する。
    if (data.role == CharacterRole::Companion && data.FindAction<CombatHealDesc>())
    {
        for (const auto& [id, settings] : data.resources)
        {
            if (registry.resources.contains(id))
            {
                continue;
            }
            auto pool = std::make_shared<AbilityResource>(AbilityResource{ResourcePool(settings.maximum), {}});
            registry.resources.emplace(id, pool);
            residents.push_back({pool, [this, pool, regen = settings.regenPerSecond](float dt)
            {
                pool->cooldown.Update(dt);
                if (!body.IsDefeated())
                {
                    pool->pool.Restore(regen * dt);
                }
            }});
        }
    }
    body.mResources = std::move(registry.resources);
    mRequestEffect = std::move(registry.requestEffect);
    // 提供元への個体固有のバインドと装飾を反映する。
    for (const auto& ref : data.ActionsOf<PresetActionDesc>())
    {
        auto& spec = registry.actions.at(ref.id);
        spec = registry.actions.at(registry.presets.at(ref.preset));
        spec.id = ref.id;
        spec.source = ActionSource::Character;
    }
    for (const auto& [id, users] : requested)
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
        auto& prepared = asset.behaviors.at(row.id);
        bindings[row.id] = {std::move(prepared.actions), registry.ResolveParameters(row),
                            registry.StateParameters(row).parameterSchema, std::move(prepared.slots)};
        behaviors.emplace(row.id, std::move(prepared.instance));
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
    machine.Start(definition.initial, std::move(ids), [this, inherit = std::move(registry.inheritFlight)]
        (const auto& id, Phase phase, const Transition* change)
    {
        Select(id);
        if (phase == Phase::Resume)
        {
            controller.Resume(id);
        }
        behaviors.at(id)->Lifecycle(context, phase);
        if (phase == Phase::Exit || phase == Phase::Suspend)
        {
            auto* gravity = body.Gravity();
            if (gravity && gravity->IsAltitudeControlled() && !gravity->IsLanding())
            {
                if (change && inherit && inherit(context, *change))
                {
                    body.ApplyMovementInput({});
                }
                else
                {
                    EndFlight(*gravity, FlightEnd::Land);
                }
            }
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

void CharacterRuntime::EmitSignal(EventEmissionDesc emission)
{
    // 初回 Enter ではレジストリが未接続のため、発行時点の標的を保持する。
    PendingSignal signal{std::move(emission),{actorId,body.GetTargetHandle().InstanceId(),context.owner,body.PlacementId()},0};
    if (!signal.emission.scope || signal.emission.scope == EventScope::Target)
    {
        const auto* locked = body.GetLockedTarget();
        signal.target = locked ? Prefab::TargetId(locked) : context.target.InstanceId();
    }
    if (auto bus = sceneEvents.lock(); bus && actorSlot.Connected())
    {
        Send(*bus, std::move(signal));
    }
    else if (starting)
    {
        initialEvents.push_back(std::move(signal));
    }
}

void CharacterRuntime::Send(EventBus& bus, PendingSignal signal)
{
    const auto& emission = signal.emission;
    const auto scope = emission.scope ? *emission.scope : bus.Registry().Get(emission.event).defaultScope;
    if (scope == EventScope::Target && !signal.target)
    {
        return;
    }
    bus.EmitSignal(std::move(signal.emission),std::move(signal.source),
                   scope == EventScope::Target ? signal.target : 0);
}

void EventInbox::Push(const Event& event)
{
    if (entries.size() == Capacity)
    {
        // 退場要求は通常の通知で押し出さない。
        auto it = std::ranges::find_if(entries, [](const Event& e) {
            return e.name != Events::Character::ExitRequested;
        });
        if (it == entries.end())
        {
            return;
        }
        entries.erase(it);
    }
    entries.push_back(event);
}

void CharacterRuntime::Receive(const Event& event)
{
    if (event.scope == EventScope::Self && !event.source.state.empty() && event.source.state != context.owner)
    {
        return;
    }
    const bool pendingExit = event.name == Events::Character::ExitRequested &&
                             body.GetLifecycleState() == LifecycleState::Spawning;
    if ((body.IsActive() || pendingExit) && !body.IsDefeated() && machine.Depth())
    {
        context.events.Push(event);
    }
}

void CharacterRuntime::AttachEventBus(const std::shared_ptr<EventBus>& bus)
{
    if (!bus)
    {
        throw std::invalid_argument("Missing scene event bus");
    }
    const auto id = body.GetTargetHandle().InstanceId();
    for (const auto& name : eventReferences)
    {
        bus->Registry().Get(name);
    }
    ValidateSceneSlots(subscriptions, &bus->Registry());
    auto receive = [this](const Event& event) { Receive(event); };
    std::vector<Connection> connections;
    for (const auto& slot : subscriptions)
    {
        connections.push_back(bus->ConnectSceneSlot(id, slot, receive));
    }
    actorSlot = bus->ConnectActor(id, receive);
    sceneSlots = std::move(connections);
    context.events.clear();
    sceneEvents = bus;
    for (auto& event : initialEvents)
    {
        event.source.placementId = body.PlacementId();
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
    sceneSlots.clear();
    context.events.clear();
    sceneEvents.reset();
}

void CharacterRuntime::Select(const std::string& id)
{
    const auto& binding = bindings.at(id);
    context.owner = id;
    context.allowed = binding.actions;
    context.actionSlots = binding.slots;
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
        for (const auto& p : character::ExitStageParameters)
        {
            tuning.exitStage.*p.member = binding.args.at(p.key);
        }
    }
    else if (binding.schema == "ToyKit.Flee" || binding.schema == "ToyKit.Preset.TimedFlee")
    {
        tuning.fleeSpeed = binding.args.at("moveSpeed");
    }
    else if (binding.schema == "ToyKit.Preset.FollowLeader" || binding.schema == "ToyKit.Preset.AerialFollow")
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
    if (!playing)
    {
        body.SetDialogueMotionEnabled(false);
    }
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
            // 会話状態に入った演者だけを対象にし、通常の攻撃などは停止したままにする。
            body.SetDialogueMotionEnabled(playing);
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
        // 単発モーションで索敵を休んでいる間も道筋は記録する。
        if (mGroundFollow)
        {
            const auto* leader = context.leader.Resolve();
            const bool blocked = mGroundFollow->Observe(body, ValidActionTarget(leader) ? leader : nullptr, dt);
            context.traits["routeBlocked"] = blocked && (!mFlyingCompanion || body.IsGrounded()) ? 1.f : 0.f;
        }
        if ((!body.IsMovable() || body.IsPlayingAnimationOnce()) && !context.events.contains(Events::Character::ExitRequested))
        {
            // 空中で攻撃中の仲間も合流距離を監視し、次弾の判定より先に降下を開始する。
            if (mFlyingCompanion && body.IsAttacking() && body.Gravity() && body.Gravity()->IsAltitudeControlled())
            {
                sense(dt);
                if (regrouping)
                {
                    EndFlight(*body.Gravity(), FlightEnd::Land);
                }
            }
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
    if (auto it = context.traits.find("flight"); it != context.traits.end())
    {
        const auto* gravity = body.Gravity();
        it->second = static_cast<float>(ReadFlightPhase(*gravity));
        // 昇降中は移動の要求を受けず、遷移と常駐処理は止めない。
        if (gravity->IsAltitudeControlled() && !gravity->AtAltitude())
        {
            controller.Update(body, dt);
            UpdateResidents(dt);
            machine.Advance(dt);
            return;
        }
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
void CharacterRuntime::ReloadScripts(PreparedBehaviors prepared)
{
    if (machine.Depth() != 1)
    {
        throw std::runtime_error("Resume before reloading scripts");
    }
    for (const auto& [id, next] : prepared)
    {
        if (!next.instance || bindings.at(id).slots != next.slots ||
            !std::ranges::is_permutation(bindings.at(id).actions, next.actions))
        {
            throw std::runtime_error(id + ": Actions changed. Stop and Play to rebuild the character.");
        }
    }
    for (auto& [id, next] : prepared)
    {
        auto& current = behaviors.at(id);
        if (machine.Current() == id)
        {
            current->Lifecycle(context, Phase::Exit);
        }
        controller.Leave(body, id, false, "Reload");
        current = std::move(next.instance);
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
