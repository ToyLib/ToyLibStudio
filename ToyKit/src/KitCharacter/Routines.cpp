#include "KitCharacter/Behavior/CombatBehavior.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitBehavior/ChaseBehavior.h"
#include "KitBehavior/FleeBehavior.h"
#include "KitBehavior/Actions/FleeAction.h"
#include "KitBehavior/Actions/IdleAction.h"
#include "KitBehavior/Actions/ObserveAction.h"
#include "KitBehavior/Actions/ReturnAction.h"
#include "KitBehavior/Actions/WanderAction.h"
#include "KitCharacter/Character.h"
#include "KitScript/LuaBehavior.h"
#include "Utils/Log.h"

namespace toy::kit::character {

namespace {

// 普段の行動の部品。発見の遷移を先に登録できるよう、状態の一覧と配線を分けて持つ。
struct RoutineBlock
{
    std::vector<CombatState> states; // 発見で戦闘に入れる状態
    CombatState home;                // 戦闘が終わったら戻る状態
    std::function<void(CombatBehavior&)> add;
};

// NPC と敵で待機・歩行の周期を共有する。逃走型は中断条件が異なる。
template<class State>
void AddWanderActions(CompositeBehavior<State>& ai, const CharacterMotions& motions, float blend, float radius)
{
    ai.AddAction(State::Idle, std::make_unique<IdleAction>(motions.idle, blend), 1.0f, 2.0f);
    ai.AddAction(State::Wander, std::make_unique<WanderAction>(motions.wander, blend, radius), 2.0f, 3.0f);
}

template<class State>
void AddWanderCycle(CompositeBehavior<State>& ai, const CharacterMotions& motions, float blend, float radius)
{
    AddWanderActions(ai, motions, blend, radius);
    const auto elapsed = [](const ActionContext& ctx) { return ctx.elapsedTime >= ctx.duration; };
    ai.AddTransition(State::Idle, State::Wander, elapsed, "elapsed");
    ai.AddTransition(State::Wander, State::Idle, elapsed, "elapsed");
}

void AddRoamingPattern(CombatBehavior& ai, const toy::kit::FleeBehaviorDesc& desc,
                       const CharacterMotions& motions, float radius)
{
    using State = CombatState;
    constexpr float immediateFleeChance = 0.70f;
    constexpr float injuredFleeChance = 0.95f;
    constexpr float safeDistance = 15.0f;
    AddWanderActions(ai, motions, desc.animBlendSec, radius > 0 ? radius : 3.0f);
    ai.AddAction(State::Return, std::make_unique<ReturnAction>(motions.returnHome, desc.animBlendSec, 3.0f));
    ai.AddAction(State::Alert, std::make_unique<ObserveAction>(
        motions.alert, desc.animBlendSec, desc.loseDistance), 0.5f, 1.0f);
    ai.AddAction(State::Flee, std::make_unique<FleeAction>(
        motions.flee, desc.animBlendSec, desc.moveSpeed, desc.stopRange),
        desc.fleeDurationMin, desc.fleeDurationMax);
    ai.AddAction(State::Observe, std::make_unique<ObserveAction>(motions.observe, desc.animBlendSec, desc.loseDistance),
                  desc.observeDurationMin, desc.observeDurationMax);

    const auto tooClose = [range = desc.stopRange](const ActionContext& ctx)
    {
        return range > 0.0f && ctx.TargetDistance() <= range;
    };
    const auto lost = [range = desc.loseDistance](const ActionContext& ctx)
    {
        return !ctx.target || ctx.TargetDistance() > range;
    };

    const auto elapsed = [](const ActionContext& ctx) { return ctx.elapsedTime >= ctx.duration; };
    const auto detected = [tooClose](const ActionContext& ctx)
    {
        return ctx.target && ctx.body.CanSee(*ctx.target) && !tooClose(ctx);
    };
    // 発見時だけ判断し、警戒中は再抽選しない。近距離では即座に逃げる。
    const auto fleeChance = [range = desc.resumeFleeDistance](const ActionContext& ctx)
    {
        if (ctx.TargetDistance() <= range)
        {
            return 1.0f;
        }
        const auto& body = static_cast<const Character&>(ctx.body);
        return body.GetHp() < body.GetMaxHp() ? injuredFleeChance : immediateFleeChance;
    };
    for (State state : {State::Idle, State::Wander})
    {
        ai.AddChoice(state, State::Flee, State::Alert, detected, fleeChance, "noticed");
    }
    ai.AddTransition(State::Alert, State::Return, lost, "lost");
    ai.AddTransition(State::Alert, State::Idle, tooClose, "too-close");
    ai.AddTransition(State::Alert, State::Flee, [elapsed, range = desc.resumeFleeDistance](const ActionContext& ctx)
    {
        return ctx.TargetDistance() <= range || (elapsed(ctx) && ctx.target && ctx.body.CanSee(*ctx.target));
    }, "approached");
    ai.AddTransition(State::Alert, State::Observe, elapsed, "elapsed");

    ai.AddTransition(State::Idle, State::Wander, [elapsed, tooClose](const ActionContext& ctx)
    {
        return elapsed(ctx) && !tooClose(ctx);
    }, "elapsed-clear");
    ai.AddTransition(State::Wander, State::Idle, [elapsed, tooClose](const ActionContext& ctx)
    {
        return elapsed(ctx) || tooClose(ctx);
    }, "elapsed-or-close");

    ai.AddTransition(State::Flee, State::Return, lost, "lost");
    ai.AddTransition(State::Flee, State::Idle, tooClose, "too-close");
    ai.AddTransition(State::Flee, State::Observe, [elapsed](const ActionContext& ctx)
    {
        return ctx.duration > 0.0f && elapsed(ctx);
    }, "elapsed");
    ai.AddTransition(State::Observe, State::Return, lost, "lost");
    ai.AddTransition(State::Observe, State::Flee,
        [tooClose, elapsed, range = desc.resumeFleeDistance](const ActionContext& ctx)
        {
            return elapsed(ctx) && ctx.TargetDistance() <= range && !tooClose(ctx);
        }, "resume");
    ai.AddTransition(State::Observe, State::Return, [elapsed](const ActionContext& ctx)
    {
        return elapsed(ctx) && ctx.TargetDistance() > safeDistance;
    }, "safe");

    // 帰路でプレイヤーに近づいたら、安全な距離で立ち止まって様子を見る。
    ai.AddTransition(State::Return, State::Observe, [](const ActionContext& ctx)
    {
        return ctx.TargetDistance() <= safeDistance;
    }, "watch");
    ai.AddTransition(State::Return, State::Idle, [](const ActionContext& ctx)
    {
        return GetDistanceXZ(ctx.body, ctx.homePosition) < 0.1f;
    }, "arrived");
}

//--- 待機 ---------------------------------------------------------------------
RoutineBlock StandRoutine(const CombatBehaviorDesc& combat)
{
    using State = CombatState;
    return {{State::Idle}, State::Idle, [motions = combat.motions, blend = combat.animBlendSec](CombatBehavior& ai)
    {
        ai.AddAction(State::Idle, std::make_unique<IdleAction>(motions.idle, blend));
    }};
}

//--- 徘徊 ---------------------------------------------------------------------
RoutineBlock WanderRoutine(const CombatBehaviorDesc& combat, float radius)
{
    using State = CombatState;
    return {{State::Idle, State::Wander, State::Return}, State::Return,
            [motions = combat.motions, blend = combat.animBlendSec, radius](CombatBehavior& ai)
    {
        AddWanderCycle(ai, motions, blend, radius);
        ai.AddAction(State::Return, std::make_unique<ReturnAction>(motions.returnHome, blend, 3.0f));
        // 戦闘で遠くまで追いかけた後は、一定速度で出現地点へ戻ってから徘徊を再開する。
        ai.AddTransition(State::Return, State::Idle, [](const ActionContext& ctx)
        {
            return GetDistanceXZ(ctx.body, ctx.homePosition) < 0.1f;
        }, "arrived");
    }};
}

//--- 逃走 ---------------------------------------------------------------------
RoutineBlock FleeRoutine(const CombatBehaviorDesc& combat, const toy::kit::FleeBehaviorDesc& flee, float radius)
{
    using State = CombatState;
    return {{State::Idle, State::Wander, State::Return, State::Alert, State::Flee, State::Observe}, State::Return,
            [motions = combat.motions, flee, radius](CombatBehavior& ai)
    {
        AddRoamingPattern(ai, flee, motions, radius);
    }};
}

RoutineBlock SelectRoutine(const CombatBehaviorDesc& desc)
{
    // 逃走の指定があれば徘徊より優先する。
    if (desc.roaming)
    {
        return FleeRoutine(desc, *desc.roaming, desc.wanderRadius);
    }
    if (desc.wanderRadius > 0.0f)
    {
        return WanderRoutine(desc, desc.wanderRadius);
    }
    return StandRoutine(desc);
}

} // namespace

//=============================================================================
// 平常時と戦闘時の行動を組み合わせる
//  選んだ行動パターンに応じて、戦闘を終えたときの戻り先と索敵を行う状態を決める。
//=============================================================================
std::unique_ptr<CombatBehavior> BuildCombatBehavior(const CombatBehaviorDesc& combat)
{
    const auto routine = SelectRoutine(combat);
    auto behavior = std::make_unique<CombatBehavior>(combat, routine.home);

    // 同じ状態からの遷移は先に登録したものが勝つので、発見は普段の行動より先に登録する。
    // OnDamage の場合は CombatBehavior::OnStart で被弾通知を購読する。
    if (combat.trigger == CombatTrigger::OnSight)
    {
        AddSightTrigger(*behavior, routine.states, combat.disengageDistance);
    }
    routine.add(*behavior);
    return behavior;
}

// 非戦闘 NPC の Idle は本体だけで待機できるため、行動を生成しない。
std::unique_ptr<IBehavior> BuildNPCBehavior(const CharacterData& c, Routine routine, Prefab* target,
                                             const std::filesystem::path& assets)
{
    switch (routine)
    {
    case Routine::Idle:
        return nullptr;
    case Routine::Wander:
    {
        auto ai = std::make_unique<CompositeBehavior<Routine>>(Routine::Idle);
        AddWanderCycle(*ai, c.motions, 0.5f, c.behavior.wanderRadius);
        return ai;
    }
    case Routine::Flee:
    {
        auto desc = c.behavior.flee;
        desc.idleAnim = c.motions.idle;
        desc.fleeAnim = c.motions.flee;
        auto ai = std::make_unique<FleeBehavior>(desc);
        ai->SetTarget(target);
        return ai;
    }
    case Routine::Lua:
    {
        const auto file = NPCScriptPath(assets, c.behavior.script);
        if (file.empty() || c.role != CharacterRole::NPC)
        {
            toy::LogError("[NPC] Invalid Lua script: %s", c.behavior.script.c_str());
            return nullptr;
        }
        auto ai = std::make_unique<LuaBehavior>(file);
        if (target) ai->SetTarget(target->GetTargetHandle());
        ai->SetParameters(c.behavior.scriptParameters);
        ai->SetNPCMotions(c.motions.idle, c.motions.wander);
        return ai;
    }
    case Routine::Chase:
    {
        auto desc = c.behavior.chase;
        desc.idleAnim = c.motions.idle;
        desc.chaseAnim = c.motions.chase;
        auto ai = std::make_unique<ChaseBehavior>(desc);
        ai->SetTarget(target);
        return ai;
    }
    }
    return nullptr;
}

} // namespace toy::kit::character
