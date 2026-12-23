#include "KitCharacter/AttackAction.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {
namespace {
using character::CombatPersonality;

float Reach(const Character& body, const Prefab& target, const CombatPersonality& style)
{
    return style.AttackStartRange(body.MeleeReach(target.GetBodyCollider()));
}

bool Valid(const Prefab* target)
{
    return target && target->IsActive() && !target->IsDefeated();
}

// 近接攻撃が届くまで追い、攻撃の終了と再使用間隔を待って次の一撃を要求する。
class BasicMelee final : public Behavior
{
    float cooldown = 0;
    ActionHandle attack = 0;
    void Lifecycle(BehaviorContext&, Phase phase) override
    {
        if (phase == Phase::Enter)
        {
            attack = 0;
            cooldown = 0;
        }
    }
    void Tick(BehaviorContext& ctx, float dt) override
    {
        cooldown = std::max(0.f, cooldown - dt);
        if (attack && ctx.Status(attack).status == ActionStatus::Running)
        {
            return;
        }
        attack = 0;
        const auto distance = ctx.Distance();
        if (!distance)
        {
            return;
        }
        if (*distance > ctx.Trait("meleeReach").value())
        {
            ctx.Request("ToyKit.Chase");
        }
        else if (cooldown > 0)
        {
            ctx.Request("ToyKit.Observe");
        }
        else
        {
            const auto result = ctx.Request("ToyKit.Melee");
            if (result.result == ActionResult::Started)
            {
                attack = result.handle;
                cooldown = ctx.tuning.combat.attackCooldownSec;
            }
        }
    }
};

// 状態の継続中は指定されたアクションを毎回要求し、実行可否の判定をコントローラーに任せる。
struct RepeatAction final : Behavior
{
    explicit RepeatAction(std::string action) : action(std::move(action)) {}
    void Tick(BehaviorContext& ctx, float) override
    {
        // 合流時はセンサーの returnDistance で遷移する。通常追従の停止距離で足を止めない。
        if (action == "ToyKit.FollowLeader")
        {
            ctx.Request(action, nullptr, {.stopDistance = 0.f});
        }
        else
        {
            ctx.Request(action);
        }
    }
    std::string action;
};

// 演出は開始に成功した一撃だけに紐づけ、完了・中断で購読も破棄する。
class MeleeAction final : public AttackAction
{
    PlayerMeleeOptions options;
    std::shared_ptr<void> hit;

public:
    MeleeAction(AttackSpec attack, PlayerMeleeOptions options)
        : AttackAction(attack), options(std::move(options)) {}

private:
    void OnStarted(Character& body) override
    {
        if (options.onStart) options.onStart();
        if (options.onHit)
        {
            hit = body.OnAttackHit().Subscribe([callback = options.onHit](const auto&) { callback(); });
        }
    }
};
} // namespace

ActionSpec MakeMeleeAction(const CharacterDesc& data, PlayerMeleeOptions options)
{
    ActionSpec melee{"ToyKit.Melee", "割り当てた攻撃モーションで近接攻撃する", {}};
    melee.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
    AttackSpec attack{};
    if (data.role == CharacterRole::Player)
    {
        const auto clips = data.ResolvePlayerMotions();
        attack = {clips.attack, clips.idle, options.timing, data.ResolveLockOn(), options.flags};
    }
    else
    {
        // Agent は現在の対象と State の間合いを使い、射程外なら追跡に戻す。
        melee.canStart = [](const Character& body, const ActionRequest& r) {
            return Valid(r.target) && GetDistanceXZ(body, r.target->GetPosition()) <= Reach(body, *r.target, r.State().combat);
        };
        attack = {data.motions.attack, data.motions.idle, {0.f, 1.f}, false, AnimFlags::None, true, true};
    }
    melee.create = [attack, options = std::move(options)] {
        return std::make_unique<MeleeAction>(attack, options);
    };
    return melee;
}

// 敵と仲間の戦闘設定をもとに、追跡や攻撃中に要求できるアクションを登録する。
void CharacterRegistry::CombatActions(const CharacterDesc& data)
{
    auto repeat = [&](const char* id, std::string action) {
        BehaviorSpec spec{{action}, [action](const auto&) { return std::make_unique<RepeatAction>(action); }};
        spec.preset = true;
        if (action == "ToyKit.Alert")
        {
            spec.defaults["delay"] = 1.f;
        }
        behaviors.emplace(id, std::move(spec));
    };
    repeat("ToyKit.Watch", "ToyKit.Alert");
    repeat("ToyKit.Pursue", "ToyKit.Chase");
    auto meleeBehavior = StandardSchemas().at("ToyKit.Battle");
    meleeBehavior.preset = true;
    meleeBehavior.requiredActions = {"ToyKit.Chase", "ToyKit.Melee", "ToyKit.Observe"};
    meleeBehavior.create = [](const auto&) { return std::make_unique<BasicMelee>(); };
    behaviors.emplace("ToyKit.BasicMelee", std::move(meleeBehavior));
    conditions.emplace("ToyKit.InMeleeRange", [](const Observation& o) {
        return Valid(o.target) && GetDistanceXZ(o.body, o.target->GetPosition()) <= o.meleeReach;
    });
    conditions.emplace("ToyKit.TargetSeen", [](const Observation& o) {
        return Valid(o.target) && GetDistanceXZ(o.body, o.target->GetPosition()) < o.detectionDistance && o.body.CanSee(*o.target);
    });
    conditions.emplace("ToyKit.Attacked", [](const Observation& o) { return o.attacked && Valid(o.target); });
    conditions.emplace("ToyKit.TargetLost", [](const Observation& o) {
        return !Valid(o.target) || GetDistanceXZ(o.body, o.target->GetPosition()) >= o.disengageDistance;
    });
    conditions.emplace("ToyKit.AtHome", [](const Observation& o) { return GetDistanceXZ(o.body, o.home) <= .1f; });

    if (data.role == CharacterRole::Companion)
    {
        repeat("ToyKit.Regroup", "ToyKit.FollowLeader");
        conditions.emplace("ToyKit.Regrouping", [](const Observation& o) { return o.regrouping; });
        conditions.emplace("ToyKit.Regrouped", [](const Observation& o) { return !o.regrouping; });
    }

    CombatMovementActions(data);
    RegisterAction(MakeMeleeAction(data));
}

void CharacterRuntime::ConfigureCombat(const CharacterDesc& data, character::EnemyTargeting targeting,
                                      Prefab* player, character::CompanionDesc distances)
{
    // 初回 Enter と同じフレーム内の書き換えも、索敵周期に依存せず反映する。
    body.mStatusChanged = [this](const std::optional<CharacterStatus>& status) {
        if (status && status->maxHp > 0)
        {
            context.traits["healthRatio"] = float(status->hp) / status->maxHp;
        }
        else
        {
            context.traits.erase("healthRatio");
        }
    };
    body.mStatusChanged(body.GetStatus());
    context.traits["meleeReach"] = 0.f;
    body.PlayAnimation(data.motions.idle);
    auto attacker = std::make_shared<TargetHandle>();
    body.OnDamaged().Connect([this, attacker, clips = data.motions](const DamageEvent& e) {
        body.SetAttackColliderActive(false);
        if (const auto status = body.GetStatus(); status && status->defeated)
        {
            // SpawnGroup no longer ticks dying actors. Apply death before starting the fade.
            for (const auto& rule : agent.rules)
            {
                if (rule.request.reason == "ToyKit.Defeated" && (rule.from == "*" || rule.from == machine.Current()))
                {
                    if (machine.Apply(rule.request))
                    {
                        reason = rule.request.reason;
                    }
                    break;
                }
            }
            body.PlayAnimationOnce(clips.death, -1);
            body.BeginDying(status->despawnOnDeath);
        }
        else
        {
            attacked = true;
            *attacker = e.attacker;
            body.PlayAnimationOnce(clips.hitReact);
        }
        body.StartHitStop(.08f);
    });

    const auto fallback = player ? player->GetTargetHandle() : TargetHandle{};
    const bool ally = data.role == CharacterRole::Companion;
    if (ally)
    {
        context.leader = fallback;
        context.traits["leaderDistance"] = -1.f;
    }
    if (ally || targeting == character::EnemyTargeting::PlayerTeam)
    {
        context.target = {};
    }
    sense = [this, ally, distances, targeting, fallback, attacker, cooldown = 0.f, policy = settings.targeting](float dt) mutable {
        if (ally)
        {
            const auto* leader = context.leader.Resolve();
            const float distance = Valid(leader) ? GetDistanceXZ(body, leader->GetPosition()) : -1.f;
            context.traits["leaderDistance"] = distance;
            regrouping = distance < 0 || distance > (regrouping ? distances.returnDistance : distances.maxLeaderDistance);
            if (regrouping)
            {
                context.target = {};
            }
        }
        if (ally ? !regrouping : targeting == character::EnemyTargeting::PlayerTeam)
        {
            auto valid = [&](const TargetHandle& handle, float range) {
                auto* actor = dynamic_cast<Character*>(handle.Resolve());
                return Valid(actor) && (ally ? actor->IsEnemyTeamBody() : actor->IsPlayerTeamBody()) && GetDistanceXZ(body, actor->GetPosition()) < range;
            };
            if (!valid(context.target, context.tuning.disengageDistance))
            {
                context.target = {};
                cooldown = 0;
            }
            cooldown = std::max(0.f, cooldown - dt);
            if (attacked && cooldown == 0 && valid(*attacker, settings.detectionDistance) && attacker->Resolve() != context.target.Resolve())
            {
                context.target = *attacker;
                cooldown = policy.switchCooldownSec;
            }
            if (!context.target.Resolve())
            {
                const auto next = ally ? TargetSelector{.policy = policy.policy}.Select(body)
                                       : character::SelectPlayerTeamTarget(body, {}, policy.policy);
                if (valid(next, settings.detectionDistance) && (!ally || body.CanSee(*next.Resolve())))
                {
                    context.target = next;
                }
                else if (!ally && attacked && valid(fallback, settings.detectionDistance))
                {
                    context.target = fallback;
                }
            }
        }
        *attacker = {};
        auto* target = context.target.Resolve();
        context.traits["meleeReach"] = Valid(target) ? Reach(body, *target, context.tuning.combat) : 0.f;
    };
}

} // namespace toy::kit::runtime
