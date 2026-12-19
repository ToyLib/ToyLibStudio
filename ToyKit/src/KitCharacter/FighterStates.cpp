#include "FighterStates.h"
#include "KitBehavior/Actions/ReturnAction.h"
#include "KitCharacter/Behavior/CombatBehavior.h"

namespace toy::kit::character {
namespace {

// 追跡・攻撃・離脱は戦闘ごとに初期化する。索敵と被弾通知は外側だけが担当する。
class BattleBehavior final : public IBehavior
{
public:
    explicit BattleBehavior(const CharacterData& c)
        : desc(MakeCombatBehaviorDesc(c, {Routine::Idle, CombatTrigger::OnSight})) {}

    void OnEnter(AgentContext& ctx) override
    {
        combat = BuildCombatBehavior(desc);
        combat->SetTarget(ctx.TargetRef());
        combat->OnStart(ctx.Body());
        combat->RequestState(CombatState::Chase);
    }
    void OnUpdate(Prefab& body, float dt) override
    {
        auto& ctx = *StateContext();
        if (!ctx.Target()) return;
        combat->SetTarget(ctx.TargetRef());
        combat->OnUpdate(body, dt);
    }
    void OnExit(AgentContext& ctx) override
    {
        static_cast<Character&>(ctx.Body()).SetAttackColliderActive(false);
        combat.reset();
    }
    CombatBehaviorDesc desc;
    std::unique_ptr<CombatBehavior> combat;
};

class ReturnHomeBehavior final : public IBehavior
{
public:
    explicit ReturnHomeBehavior(int clip) : action(clip, .2f, 3.f) {}
    void OnEnter(AgentContext& ctx) override { action.OnEnter(Context(ctx)); }
    void OnUpdate(Prefab&, float dt) override { action.OnUpdate(Context(*StateContext()), dt); }
private:
    static ActionContext Context(AgentContext& ctx)
    {
        return {ctx.Body(), nullptr, ctx.Elapsed(), 0, ctx.HomePosition()};
    }
    ReturnAction action;
};

struct Targeting
{
    bool companion, fixed;
    CompanionDesc distances;
    TargetingDesc policy;
    float range;
    TargetHandle player, attacker;
    bool returning = false;
    float cooldown = 0;

    void Update(AgentContext& ctx, float dt)
    {
        auto& body = ctx.Body();
        auto* source = dynamic_cast<Character*>(attacker.Resolve());
        attacker = {};
        if (companion)
        {
            auto* leader = ctx.LeaderRef().Resolve();
            returning = !leader || !leader->IsActive() || leader->IsDefeated() ||
                GetDistanceXZ(body, leader->GetPosition()) >
                    (returning ? distances.returnDistance : distances.maxLeaderDistance);
            if (returning)
            {
                ctx.SetTarget({});
                cooldown = 0;
                return;
            }
        }
        auto valid = [&](const Prefab* target) {
            if (!target || !target->IsActive() || target->IsDefeated() ||
                GetDistanceXZ(body, target->GetPosition()) >= range) return false;
            if (fixed) return true;
            auto* actor = dynamic_cast<const Character*>(target);
            return actor && (companion ? actor->IsEnemyTeamBody() : actor->IsPlayerTeamBody());
        };
        auto* current = ctx.Target();
        const bool retained = valid(current);
        cooldown = retained ? std::max(0.f, cooldown - dt) : 0.f;
        if (!fixed && cooldown == 0 && valid(source))
        {
            if (source != current) cooldown = policy.switchCooldownSec;
            ctx.SetTarget(source->GetTargetHandle());
            return;
        }
        if (retained) return;
        const auto candidate = fixed ? player :
            companion ? TargetSelector{.policy = policy.policy}.Select(body) :
                        SelectPlayerTeamTarget(body, {}, policy.policy);
        auto* next = candidate.Resolve();
        ctx.SetTarget(valid(next) && body.CanSee(*next) ? candidate : TargetHandle{});
    }
};
} // namespace

const CombatBehavior* ActiveCombat(const IBehavior* behavior)
{
    if (auto* battle = dynamic_cast<const BattleBehavior*>(behavior)) return battle->combat.get();
    return dynamic_cast<const CombatBehavior*>(behavior);
}

void ConfigureFighter(AgentStateBuilder& builder, const CharacterData& c, Prefab* target, EnemyTargeting targeting)
{
    const bool ally = c.role == CharacterRole::Companion;
    const auto handle = target ? target->GetTargetHandle() : TargetHandle{};
    auto focus = std::make_shared<Targeting>(Targeting{ally, !ally && targeting == EnemyTargeting::Fixed,
        c.companion, c.behavior.targeting, c.behavior.disengageDistance, handle, {}});
    builder.SetInitializer([focus](AgentContext& ctx) {
        if (focus->companion) ctx.SetLeader(focus->player);
        auto& body = static_cast<Character&>(ctx.Body());
        body.OnDamaged().Connect([focus](const DamageEvent& e) { focus->attacker = e.attacker; });
        ctx.SetBeforeUpdate([focus](AgentContext& context, float dt) { focus->Update(context, dt); });
    });
}

void RegisterFighterStates(CharacterStateRegistry& registry)
{
    auto& behaviors = registry.behaviors;
    auto& rules = registry.conditions;
    behaviors.Add("ToyKit.Combat", {"追跡・攻撃・離脱を戦闘 AI に任せる", {}, {"attack", "chase"},
        [](const auto& c, const auto&, const auto&) { return std::make_unique<BattleBehavior>(c); }});
    behaviors.Add("ToyKit.Inactive", {"死亡時の姿勢を維持", {}, {"death"},
        [](const auto&, const auto&, const auto&) { return std::make_unique<IBehavior>(); }});
    rules.Add("ToyKit.Defeated", {"HP が 0 になった", {}, [](const auto&) {
        return [](const AgentContext& ctx) { return ctx.Body().IsDefeated(); };
    }, true});
    rules.Add("ToyKit.HasTarget", {"戦闘対象がいる", {}, [](const auto&) {
        return [](const AgentContext& ctx) { return ctx.Target() != nullptr; };
    }});
    rules.Add("ToyKit.NoTarget", {"戦闘対象を失った", {}, [](const auto&) {
        return [](const AgentContext& ctx) { return !ctx.Target(); };
    }});
    if (registry.role == CharacterRole::Companion)
    {
        behaviors.Add("ToyKit.Follow", {"リーダーに追従・合流", {}, {"idle", "chase"},
            [](const auto& c, const auto&, const auto&) { return MakeFollowLeaderBehavior(c); }});
        return;
    }
    behaviors.Add("ToyKit.Patrol", {"出現地点の周囲を巡回", {}, {"idle", "wander"},
        [](const auto& c, const auto&, const auto&) {
            return BuildCombatBehavior(MakeCombatBehaviorDesc(c, {Routine::Wander, CombatTrigger::None}));
        }});
    behaviors.Add("ToyKit.ReturnHome", {"出現地点に帰還", {}, {"returnHome"},
        [](const auto& c, const auto&, const auto&) { return std::make_unique<ReturnHomeBehavior>(c.motions.returnHome); }});
    rules.Add("ToyKit.AtHome", {"出現地点に到着", {}, [](const auto&) {
        return [](const AgentContext& ctx) { return NearXZ(ctx.Body().GetPosition(), ctx.HomePosition(), .1f); };
    }});
}

StateMachineData FighterMachine(CharacterRole role)
{
    const bool ally = role == CharacterRole::Companion;
    const std::string initial = ally ? "Follow" : "Patrol";
    StateMachineData machine{initial, {
        {initial, ally ? "ToyKit.Follow" : "ToyKit.Patrol", {}, {}},
        {"Battle", "ToyKit.Combat", {}, {}}, {"Dead", "ToyKit.Inactive", {}, {}}},
        {{"*", "Dead", "ToyKit.Defeated", {}},
         {initial, "Battle", "ToyKit.HasTarget", {}},
         {"Battle", ally ? "Follow" : "Return", "ToyKit.NoTarget", {}}}};
    if (!ally)
    {
        machine.states.push_back({"Return", "ToyKit.ReturnHome", {}, {}});
        machine.transitions.push_back({"Return", "Patrol", "ToyKit.AtHome", {}});
    }
    return machine;
}
} // namespace toy::kit::character
