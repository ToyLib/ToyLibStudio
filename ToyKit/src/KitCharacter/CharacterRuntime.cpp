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

CharacterRuntime::CharacterRuntime(Application* app, const character::CharacterData& data,
                                   const AgentPlacement& placement, Prefab* target, Registry registry)
    : body(app, data.role == character::CharacterRole::Player ? character::MakePlayerDesc(data)
                                                             : character::MakeNPCDesc(data)),
      context{body, target ? target->GetTargetHandle() : TargetHandle{}, controller}
{
    body.SetPosition(placement.position);
    body.SetRotation(placement.rotation);
    if (placement.scale) body.SetScale(*placement.scale);
    if (data.role == character::CharacterRole::Player)
    {
        const auto motions = data.player.motions;
        body.PlayAnimation(motions.idle);
        body.UseBehaviorMovement();
        registry.actions.emplace("ToyKit.Move", [motions](Character& actor, const ActionRequest& request) {
            if (!request.input || actor.IsPlayingAnimationOnce()) return false;
            actor.ApplyMovementInput(*request.input);
            actor.PlayAnimation(actor.GetVerticalVelocity() != 0.f ? motions.jump :
                                actor.IsMoving() ? motions.run : motions.idle);
            return true;
        });
        registry.actions.emplace("ToyKit.Jump", [motions](Character& actor, const ActionRequest&) {
            if (actor.GetVerticalVelocity() != 0.f || actor.IsPlayingAnimationOnce()) return false;
            actor.Jump();
            actor.PlayAnimation(motions.jump);
            return true;
        });
    }
    const int idle = data.role == character::CharacterRole::Player ? data.player.motions.idle : data.motions.idle;
    registry.actions.emplace("ToyKit.Idle", [idle](Character& actor, const ActionRequest&) {
        actor.PlayAnimation(idle);
        return true;
    });
    registry.actions.emplace("ToyKit.FaceTarget", [](Character& actor, const ActionRequest& request) {
        if (!request.target || !request.target->IsActive()) return false;
        FaceTowardPointXZ(actor, request.target->GetPosition());
        return true;
    });
    struct IdleBehavior final : Behavior
    {
        void Lifecycle(Context& ctx, Phase phase) override
        {
            if (phase == Phase::Enter || phase == Phase::Resume) ctx.Request("ToyKit.Idle");
        }
    };
    registry.behaviors.emplace("ToyKit.Idle", Registry::Entry{{"ToyKit.Idle"}, [] {
        return std::make_unique<IdleBehavior>();
    }});
    const auto path = app->GetAssetManager()->ResolvePath(toy::Mount::Studio,
        "Behaviors/" + data.behaviorId + ".json");
    try
    {
        std::ifstream file(path);
        using Json = nlohmann::json;
        const auto root = Json::parse(file);
        if (root.at("version") != 1 || root.at("id") != data.behaviorId)
            throw std::runtime_error("Invalid behavior ID or version");
        for (const auto& id : data.actions)
        {
            if (!registry.actions.contains(id)) throw std::runtime_error("Unknown action " + id);
            controller.actions.emplace(id, registry.actions.at(id));
        }
        std::set<std::string> ids;
        for (const auto& row : root.at("states").get_ref<const Json::array_t&>())
        {
            auto id = row.at("id").get<std::string>();
            auto name = row.at("behavior").get<std::string>();
            if (!StudioPaths::ValidId(id) || !ids.insert(id).second)
                throw std::runtime_error("Invalid or duplicate state " + id);
            if (!registry.behaviors.contains(name)) throw std::runtime_error("Unknown behavior " + name);
            const auto& spec = registry.behaviors.at(name);
            for (const auto& action : spec.requiredActions)
                if (!controller.actions.contains(action)) throw std::runtime_error(id + ": missing action " + action);
            auto behavior = spec.create();
            if (!behavior) throw std::runtime_error("Cannot create " + name);
            if (auto error = behavior->PrepareEnter(); !error.empty()) throw std::runtime_error(id + ": " + error);
            behaviors.emplace(id, std::move(behavior));
        }
        const std::map<std::string, Operation> operations{{"Change", Operation::Change}, {"Push", Operation::Push},
                                                          {"Pop", Operation::Pop}, {"Reset", Operation::Reset}};
        for (const auto& row : root.at("transitions").get_ref<const Json::array_t&>())
        {
            auto from = row.at("from").get<std::string>();
            auto to = row.value("to", std::string{});
            auto condition = row.at("condition").get<std::string>();
            auto op = operations.at(row.value("operation", "Change"));
            if ((from != "*" && !ids.contains(from)) || (op == Operation::Pop ? !to.empty() : !ids.contains(to)))
                throw std::runtime_error("Invalid transition " + from + " -> " + to);
            if (!registry.conditions.contains(condition)) throw std::runtime_error("Unknown condition " + condition);
            agent.rules.push_back({from, registry.conditions.at(condition), {op, to}});
        }
        machine.Start(root.at("initial").get<std::string>(), std::move(ids), [this](const auto& id, Phase phase) {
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
    if (auto request = agent.Decide(machine.Current(), {body, context.target.Resolve(), machine.Elapsed()}))
        machine.Apply(*request);
    GetBehavior()->Tick(context, dt);
    machine.Advance(dt);
    context.elapsed = machine.Elapsed();
}

void CharacterRuntime::ProcessInput(const InputState& input)
{
    if (machine.Depth() && body.IsActive()) GetBehavior()->Input(context, input);
}
} // namespace toy::kit::runtime
