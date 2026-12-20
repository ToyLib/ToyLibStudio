#include "KitCharacter/Character.h"
#include "KitCharacter/Behavior/CombatBehavior.h"
#include "KitBehavior/Actions/ChaseAction.h"
#include "KitBehavior/Actions/FleeAction.h"
#include "KitBehavior/Actions/ObserveAction.h"
#include "KitBehavior/Actions/StrafeAction.h"

namespace toy::kit::character {

TargetHandle SelectPlayerTeamTarget(const Prefab& observer, TargetHandle current, TargetPolicy policy)
{
    // センサーのマスクは OR 判定。候補には同じ Collider 上の両フラグを要求する。
    const TargetSelector selector{.requiredFlags = toy::C_PLAYER_TEAM | toy::C_BODY, .policy = policy};
    return selector.Select(observer, current);
}

namespace {

float AttackRange(const ActionContext& ctx, const CombatPersonality& style)
{
    if (!ctx.target)
    {
        return 0.0f;
    }
    const auto& body = static_cast<const Character&>(ctx.body);
    return style.AttackStartRange(body.MeleeReach(ctx.target->GetBodyCollider()));
}

// 攻撃の開始と後始末を担当する。攻撃後にどの行動を選ぶかは下の遷移規則で決める。
// Character 固有の移動制限と攻撃判定を使うため、Character 用の Action として定義する。
class AttackAction : public IAction
{
public:
    AttackAction(int clip, int idleClip, const CombatPersonality& style)
        : mClip(clip), mIdleClip(idleClip), mStyle(style) {}

    void OnEnter(const ActionContext& ctx) override
    {
        mStarted = false;
        // Chase で攻撃を予約してから OnEnter が呼ばれるまでに、相手の移動や
        // ノックバックで間合いが変わることがある。ここでもう一度、攻撃できるか確かめる。
        // 開始できなければ mStarted は false のままなので、攻撃後の抽選を通らず追跡に戻る。
        if (!ctx.target || ctx.target->IsDefeated() || ctx.TargetDistance() > AttackRange(ctx, mStyle))
        {
            return;
        }

        auto& body = static_cast<Character&>(ctx.body);
        FaceTowardPointXZ(body, ctx.target->GetPosition());
        if (mStyle.ApproachDistance() > 0.0f)
        {
            body.PlayAttack(mClip, mIdleClip, {0.30f, 0.55f, mStyle.attackRange, mStyle.ApproachDistance()},
                            toy::AnimFlags::None, ctx.target->GetBodyCollider());
            mStarted = !body.IsMovable();
            return;
        }
        // 踏み込みなしでは従来どおりモーション全体で判定を開く。
        body.PlayAnimationOnce(mClip, mIdleClip);
        body.SetMovable(false);
        body.SetAttackColliderActive(true);
        mStarted = true;
    }

    void OnExit(const ActionContext& ctx) override
    {
        // 通常終了のほか、外部から別の状態を予約された場合にも判定を残さない。
        if (mStarted)
        {
            static_cast<Character&>(ctx.body).CancelAttack();
        }
    }

    bool Started() const { return mStarted; }

private:
    bool mStarted { false };
    int mClip;
    int mIdleClip;
    CombatPersonality mStyle;
};

using State = CombatState;
using Condition = CombatBehavior::Condition;

// 攻撃の硬直が解けたか。
bool Recovered(const ActionContext& ctx)
{
    return static_cast<const Character&>(ctx.body).IsMovable();
}

//--- 戦闘の土台: 追跡と攻撃 ----------------------------------------------------
// 各部品は、自分の状態の最初の遷移として lost を登録する。
void AddChaseAndAttack(CombatBehavior& ai, const CombatBehaviorDesc& desc, State disengage, const Condition& lost)
{
    const auto& style = desc.personality;
    ai.AddAction(State::Chase, std::make_unique<ChaseAction>(
        desc.motions.chase, desc.motions.idle, desc.animBlendSec, style.moveSpeed, style.attackRange,
        [style](const ActionContext& ctx) { return AttackRange(ctx, style); }));
    auto attack = std::make_unique<AttackAction>(desc.motions.attack, desc.motions.idle, style);
    // AddAction に所有権を渡す前に参照先を保存し、遷移条件からこの個体の開始結果を読む。
    const auto* attackAction = attack.get();
    ai.AddAction(State::Attack, std::move(attack));

    ai.AddTransition(State::Chase, disengage, lost, "lost");
    ai.AddTransition(State::Attack, disengage, lost, "lost");
    ai.AddTransition(State::Chase, State::Attack, [style](const ActionContext& ctx)
    {
        return ctx.elapsedTime >= style.attackCooldownSec && ctx.TargetDistance() <= AttackRange(ctx, style);
    }, "in-range");
    ai.AddTransition(State::Attack, State::Chase, [attackAction](const ActionContext&)
    {
        return !attackAction->Started();
    }, "not-started");
    // 攻撃から復帰したとき、相手が間合いの2倍より遠ければ直接追い直す。
    // それより近ければ AddAfterAttack で次の動きを選ぶ。
    ai.AddTransition(State::Attack, State::Chase, [range = style.attackRange](const ActionContext& ctx)
    {
        return Recovered(ctx) && ctx.TargetDistance() > range * 2.0f;
    }, "recovered-far");
}

//--- 攻撃後の動きの選択 --------------------------------------------------------
// 登録していない状態へは遷移できないので、有効な部品に合わせて行き先を決める。
void AddAfterAttack(CombatBehavior& ai, const CombatPersonality& style, const AfterAttack& after)
{
    const State otherwise = after.strafe ? State::Strafe : State::Chase;
    if (!after.retreat)
    {
        ai.AddTransition(State::Attack, otherwise, Recovered, "recovered");
        return;
    }
    // recovered が成立したときに一度だけ抽選する。HP 未設定の個体は通常の離脱率を使う。
    ai.AddChoice(State::Attack, State::Retreat, otherwise, Recovered, [style](const ActionContext& ctx)
    {
        const auto& body = static_cast<const Character&>(ctx.body);
        const auto status = body.GetStatus();
        const bool lowHp = status && status->hp <= status->maxHp * style.lowHpRatio;
        return lowHp ? style.lowHpRetreatChance : style.retreatChance;
    }, "recovered");
}

//--- 離脱と様子見 --------------------------------------------------------------
void AddRetreat(CombatBehavior& ai, const CombatBehaviorDesc& desc, State disengage, const Condition& lost,
                bool canStrafe)
{
    const auto& style = desc.personality;
    // 通常の逃走と違い、密着状態からも離脱したいので FleeAction の stopRange は 0 にする。
    ai.AddAction(State::Retreat, std::make_unique<FleeAction>(
        desc.motions.retreat, desc.animBlendSec, style.retreatSpeed, 0.0f));
    ai.AddAction(State::CombatObserve, std::make_unique<ObserveAction>(
        desc.motions.combatObserve, desc.animBlendSec, desc.disengageDistance));

    ai.AddTransition(State::Retreat, disengage, lost, "lost");
    ai.AddTransition(State::CombatObserve, disengage, lost, "lost");
    ai.AddTransition(State::Retreat, State::CombatObserve, [seconds = style.retreatSec](const ActionContext& ctx)
    {
        return ctx.elapsedTime >= seconds;
    }, "elapsed");

    const auto watched = [seconds = style.observeSec](const ActionContext& ctx) { return ctx.elapsedTime >= seconds; };
    if (!canStrafe)
    {
        ai.AddTransition(State::CombatObserve, State::Chase, watched, "elapsed");
        return;
    }
    ai.AddChoice(State::CombatObserve, State::Strafe, State::Chase, watched,
        [chance = style.strafeAfterObserveChance](const ActionContext&) { return chance; }, "elapsed");
}

//--- 横移動 --------------------------------------------------------------------
// 様子見の後と攻撃直後の横移動は同じ状態に合流し、指定時間が過ぎたら間合いを詰める。
void AddStrafe(CombatBehavior& ai, const CombatBehaviorDesc& desc, State disengage, const Condition& lost)
{
    const auto& style = desc.personality;
    ai.AddAction(State::Strafe, std::make_unique<StrafeAction>(
        desc.motions.strafe, desc.animBlendSec, style.strafeSpeed));

    ai.AddTransition(State::Strafe, disengage, lost, "lost");
    ai.AddTransition(State::Strafe, State::Chase, [seconds = style.strafeSec](const ActionContext& ctx)
    {
        return ctx.elapsedTime >= seconds;
    }, "elapsed");
}

} // namespace

void CombatBehavior::OnStart(Prefab& body)
{
    // 生成側で追加された通常行動も含めて状態機械を初期化し、この個体の Signal を一度だけ購読する。
    CompositeBehavior::OnStart(body);
    if (mTrigger != CombatTrigger::OnDamage)
    {
        return;
    }
    static_cast<Character&>(body).OnDamaged().Connect([this, &body](const DamageEvent&)
    {
        // 攻撃者への切り替えは CharacterRuntime が担当する。ここでは指定済みの対象を追う。
        if (!body.IsDefeated())
        {
            RequestState(State::Chase);
        }
    });
}

CombatBehavior::CombatBehavior(const CombatBehaviorDesc& desc, CombatState disengage, AfterAttack after)
    : CompositeBehavior(CombatState::Idle), mTrigger(desc.trigger)
{
    // 通常行動だけの個体にも同じクラスを使う。普段の行動はこの後 RoutineBlock が登録する。
    if (mTrigger == CombatTrigger::None)
    {
        return;
    }

    // 全戦闘状態で対象の消失・撃破・距離超過を先に判定し、攻撃や抽選より戦闘終了を優先する。
    const Condition lost = [range = desc.disengageDistance](const ActionContext& ctx)
    {
        return !ctx.target || ctx.target->IsDefeated() || ctx.TargetDistance() >= range;
    };
    AddChaseAndAttack(*this, desc, disengage, lost);
    AddAfterAttack(*this, desc.personality, after);
    if (after.retreat)
    {
        AddRetreat(*this, desc, disengage, lost, after.strafe);
    }
    if (after.strafe)
    {
        AddStrafe(*this, desc, disengage, lost);
    }
}

void AddSightTrigger(CombatBehavior& ai, const std::vector<CombatState>& from, float range)
{
    const auto detected = [range](const ActionContext& ctx)
    {
        // 戦闘終了距離の境界で、発見と同時に戦闘終了になるのを避ける（開始は <、終了は >=）。
        return ctx.target && !ctx.target->IsDefeated() && ctx.TargetDistance() < range
            && ctx.body.CanSee(*ctx.target);
    };
    for (const auto state : from)
    {
        ai.AddTransition(state, CombatState::Chase, detected, "sight");
    }
}

} // namespace toy::kit::character
