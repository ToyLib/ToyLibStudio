#include "Cactoro.h"
#include "KitGameplay/MovementUtil.h"
#include <cmath>
#include <random>

namespace onitaiji {
namespace {

// Behavior とグラフで共有するのは出来事の名前だけ。帰還後の行き先はグラフが決める。
constexpr auto arrived = "Cactoro.Arrived";

thread_local std::minstd_rand generator{std::random_device{}()};

// 待機時間、進行方向、攻撃後の行動を抽選する。
float RandomUnit()
{
    return std::generate_canonical<float, 24>(generator);
}

// 出現地点を中心とする円周上に目的地を選び、待機と移動を繰り返す。
class Patrol final : public toy::kit::Behavior
{
    toy::kit::runtime::WalkOffset goal;
    float left = 0;
    bool walking = false;

    std::string Id() const override { return "OniTaiji.Cactoro.Patrol"; }
    std::vector<std::string> RequiredActions() const override { return {"ToyKit.Idle", "ToyKit.WalkToOffset"}; }

    // 新しく巡回に入るたび、まずその場で待つ。
    void Lifecycle(toy::kit::runtime::BehaviorContext& ctx, toy::kit::runtime::Phase phase) override
    {
        if (phase == toy::kit::runtime::Phase::Enter)
        {
            Wait(ctx);
        }
    }

    // 歩行が終わったら再抽選まで足を止める。
    void Wait(toy::kit::runtime::BehaviorContext& ctx)
    {
        walking = false;
        left = ctx.Param("waitMin") + RandomUnit() * (ctx.Param("waitMax") - ctx.Param("waitMin"));
        ctx.Request("ToyKit.Idle");
    }

    // 残り時間に合わせて速度を調整し、目的地は歩行中に変更しない。
    void Tick(toy::kit::runtime::BehaviorContext& ctx, float dt) override
    {
        if (left <= 0)
        {
            if (walking)
            {
                Wait(ctx);
            }
            else
            {
                walking = true;
                const float angle = RandomUnit() * 6.2831853f;
                goal = {ctx.Param("radius") * std::cos(angle), ctx.Param("radius") * std::sin(angle)};
                left = ctx.Param("walkMin") + RandomUnit() * (ctx.Param("walkMax") - ctx.Param("walkMin"));
            }
        }
        if (walking)
        {
            const auto destination = ctx.home + Vector3(goal.x, 0, goal.z);
            goal.speed = std::max(.01f, toy::kit::GetDistanceXZ(ctx.body, destination) / std::max(dt, left));
            ctx.Request("ToyKit.WalkToOffset", nullptr, goal);
        }
        left -= dt;
    }
};

// 戦闘中の一撃ごとの判断。対象を見失ったときの離脱は Agent に任せる。
class Battle final : public toy::kit::Behavior
{
    enum class Step { Chase, Attack, Retreat, Observe, Strafe };
    Step step = Step::Chase;
    float elapsed = 0;
    float side = 1;
    toy::kit::runtime::ActionHandle attack{};

    std::string Id() const override { return "OniTaiji.Cactoro.Battle"; }
    std::vector<std::string> RequiredActions() const override
    {
        return {"ToyKit.Chase", "ToyKit.Melee", "ToyKit.Retreat", "ToyKit.Observe", "ToyKit.Strafe"};
    }

    // 横移動する方向は開始時に一度だけ決める。
    void Begin(Step next)
    {
        step = next;
        elapsed = 0;
        if (step == Step::Strafe)
        {
            side = RandomUnit() < .5f ? -1.f : 1.f;
        }
    }

    // 前回の戦闘の進行状況を持ち越さない。
    void Lifecycle(toy::kit::runtime::BehaviorContext&, toy::kit::runtime::Phase phase) override
    {
        if (phase == toy::kit::runtime::Phase::Enter)
        {
            Begin(Step::Chase);
        }
    }

    // 攻撃が中断されたら追い直す。完了したときだけ残り HP に応じて後退率を変える。
    void AfterAttack(toy::kit::runtime::BehaviorContext& ctx, float distance)
    {
        const auto status = ctx.Inspect(attack).status;
        if (status == toy::kit::runtime::ActionStatus::Running)
        {
            return;
        }
        if (status != toy::kit::runtime::ActionStatus::Completed || distance > 2 * ctx.Param("attackRange"))
        {
            Begin(Step::Chase);
            return;
        }
        const auto ratio = ctx.traits.find("healthRatio");
        const bool low = ratio != ctx.traits.end() && ratio->second <= ctx.Param("lowHpRatio");
        const float chance = ctx.Param(low ? "lowHpRetreatChance" : "retreatChance");
        Begin(RandomUnit() < chance ? Step::Retreat : Step::Strafe);
    }

    // 追跡中の時間も攻撃間隔に含め、実際に開始した一撃のハンドルだけを記録する。
    void Chase(toy::kit::runtime::BehaviorContext& ctx, float distance)
    {
        ctx.Request("ToyKit.Chase");
        if (elapsed < ctx.Param("attackCooldownSec") || distance > ctx.traits.at("meleeReach"))
        {
            return;
        }
        const auto result = ctx.Start("ToyKit.Melee");
        if (result.result != toy::kit::runtime::ActionResult::Started)
        {
            return;
        }
        attack = result.handle;
        Begin(Step::Attack);
    }

    // 行動を選び直したフレームから、新しい動作を実行する。
    void Tick(toy::kit::runtime::BehaviorContext& ctx, float dt) override
    {
        const auto* target = ctx.target.Resolve();
        if (!target || !target->IsActive() || target->IsDefeated())
        {
            return;
        }
        const float distance = toy::kit::GetDistanceXZ(ctx.body, target->GetPosition());
        elapsed += dt;
        switch (step)
        {
            case Step::Attack: AfterAttack(ctx, distance); break;
            case Step::Retreat: if (elapsed >= ctx.Param("retreatSec"))
                {
                    Begin(Step::Observe);
                }
                break;
            case Step::Observe:
                if (elapsed >= ctx.Param("observeSec"))
                {
                    Begin(RandomUnit() < ctx.Param("strafeAfterObserveChance") ? Step::Strafe : Step::Chase);
                }
                break;
            case Step::Strafe: if (elapsed >= ctx.Param("strafeSec"))
                {
                    Begin(Step::Chase);
                }
                break;
            case Step::Chase: break;
        }
        switch (step)
        {
            case Step::Chase: Chase(ctx, distance); break;
            case Step::Attack: break; // 継続中の Melee が更新する。
            case Step::Retreat: ctx.Request("ToyKit.Retreat"); break;
            case Step::Observe: ctx.Request("ToyKit.Observe"); break;
            case Step::Strafe: ctx.Request("ToyKit.Strafe", nullptr, {side}); break;
        }
    }
};

// 出現地点に到着したことを次の Agent 判定へ通知する。
class ReturnHome final : public toy::kit::Behavior
{
    std::string Id() const override { return "OniTaiji.Cactoro.Return"; }
    std::vector<std::string> RequiredActions() const override { return {"ToyKit.ReturnHome"}; }

    void Tick(toy::kit::runtime::BehaviorContext& ctx, float) override
    {
        ctx.Request("ToyKit.ReturnHome");
        if (toy::kit::GetDistanceXZ(ctx.body, ctx.home) <= .1f)
        {
            ctx.Emit(arrived);
        }
    }
};

} // namespace

// 計測時のみ同じ順で抽選する。通常のゲームはランダムな初期値を使う。
void Cactoro::SeedRandom(unsigned seed)
{
    generator.seed(seed);
}

// RuleBasedAgent は死亡 Reset を優先し、通常の条件を宣言順で評価する。
// On は観測値を使う登録済み条件、OnEvent は Behavior が通知した名前を使う。
void CactoroStateMachine::Define()
{
    InitialState("Patrol");
    Agent().detectionDistance = 37.5f;
    State("Patrol").Behavior<Patrol>().Parameters({{"radius", 4.0f}}, "ToyKit.Preset.Wander");
    State("Battle").Behavior<Battle>().Parameters({
        {"attackCooldownSec", 1.0f}, {"attackRange", 4.0f}, {"moveSpeed", 8.0f},
        {"lowHpRatio", .4f}, {"lowHpRetreatChance", .9f}, {"retreatChance", .55f},
        {"retreatSec", 1.5f}, {"retreatSpeed", 6.0f}, {"observeSec", 1.0f},
        {"strafeAfterObserveChance", .6f}, {"strafeSec", .8f}, {"strafeSpeed", 3.0f},
        {"approachOnAttack", 0.0f}, {"maxApproach", 2.5f}, {"disengageDistance", 37.5f}
    }, "ToyKit.Battle");
    State("Return").Behavior<ReturnHome>();
    Defeat();

    From("Patrol").On("ToyKit.Attacked", "Battle").On("ToyKit.TargetSeen", "Battle");
    From("Battle").On("ToyKit.TargetLost", "Return");
    From("Return").OnEvent(arrived, "Patrol");
}

// 既存の Kit Action は各 Behavior の RequiredActions から自動装備する。
void Cactoro::RegisterBehaviors()
{
    Behavior<Patrol>();
    Behavior<Battle>();
    Behavior<ReturnHome>();
}

// Character ID と C++ 原本の対応をゲームと Designer に公開する。
void Cactoro::RegisterStates()
{
    StateMachine<CactoroStateMachine>("Cactoro").AssignTo("Cactoro");
}

} // namespace onitaiji
