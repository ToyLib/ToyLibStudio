#include "../Actions/RegisterActions.h"
#include "../Actions/Targeting/ActionTarget.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {
namespace {
// 近接攻撃が届くまで追い、攻撃の終了と再使用間隔を待って次の一撃を要求する。
class BasicMelee final : public Behavior
{
    float cooldown{};
    ActionHandle attack{};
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
} // namespace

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
        RegisterDefinition(id, std::move(spec));
    };
    repeat("ToyKit.Watch", "ToyKit.Alert");
    repeat("ToyKit.Pursue", "ToyKit.Chase");
    auto meleeBehavior = StandardSchemas().at("ToyKit.Battle");
    meleeBehavior.preset = true;
    meleeBehavior.requiredActions = {"ToyKit.Chase", "ToyKit.Melee", "ToyKit.Observe"};
    meleeBehavior.create = [](const auto&) { return std::make_unique<BasicMelee>(); };
    RegisterDefinition("ToyKit.BasicMelee", std::move(meleeBehavior));
    conditions.emplace("ToyKit.InMeleeRange", [](const Observation& o) {
        return ValidActionTarget(o.target) && GetDistanceXZ(o.body, o.target->GetPosition()) <= o.meleeReach;
    });
    conditions.emplace("ToyKit.TargetSeen", [](const Observation& o) {
        return ValidActionTarget(o.target) && GetDistanceXZ(o.body, o.target->GetPosition()) < o.detectionDistance && o.body.CanSee(*o.target);
    });
    conditions.emplace("ToyKit.Attacked", [](const Observation& o) { return o.attacked && ValidActionTarget(o.target); });
    conditions.emplace("ToyKit.TargetLost", [](const Observation& o) {
        return !ValidActionTarget(o.target) || GetDistanceXZ(o.body, o.target->GetPosition()) >= o.disengageDistance;
    });
    conditions.emplace("ToyKit.AtHome", [](const Observation& o) { return GetDistanceXZ(o.body, o.home) <= .1f; });

    if (data.role == CharacterRole::Companion)
    {
        repeat("ToyKit.Regroup", "ToyKit.FollowLeader");
        conditions.emplace("ToyKit.Regrouping", [](const Observation& o) { return o.regrouping; });
        conditions.emplace("ToyKit.Regrouped", [](const Observation& o) { return !o.regrouping; });
    }

    RegisterCombatActions(*this, data);
}

void CharacterRuntime::ConfigureCombat(const CharacterDesc& data, character::EnemyTargeting targeting,
                                      Prefab* player, character::CompanionDesc distances)
{
    // 初回 Enter と同じフレーム内の書き換えも、索敵周期に依存せず反映する。
    auto updateHealth = [this](const std::optional<CharacterStatus>& status)
    {
        if (status && status->maxHp > 0)
        {
            context.traits["healthRatio"] = float(status->hp) / status->maxHp;
        }
        else
        {
            context.traits.erase("healthRatio");
        }
    };
    updateHealth(body.GetStatus());
    body.OnStatusChanged().Connect(std::move(updateHealth));
    context.traits["meleeReach"] = 0.f;
    body.PlayAnimation(data.ResolveMotions().idle);
    auto attacker = std::make_shared<TargetHandle>();
    body.OnDamaged().Connect([this, attacker, clips = data.ResolveMotions()](const DamageEvent& e) {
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
        context.traits["routeBlocked"] = 0.f;
    }
    if (ally || targeting == character::EnemyTargeting::PlayerTeam)
    {
        context.target = {};
    }
    sense = [this, ally, distances, targeting, fallback, attacker, cooldown = 0.f, policy = settings.targeting,
             previous = body.GetPosition()](float dt) mutable {
        if (mFlyingCompanion)
        {
            // 壁による押し戻しを含めた前回の観測からの水平移動量。
            context.traits["travelXZ"] = GetDistanceXZ(body, previous);
            previous = body.GetPosition();
        }
        if (ally)
        {
            const auto* leader = context.leader.Resolve();
            const float distance = ValidActionTarget(leader) ? GetDistanceXZ(body, leader->GetPosition()) : -1.f;
            context.traits["leaderDistance"] = distance;
            if (mFlyingCompanion)
            {
                // 双方の飛行高度を除き、直下の地面同士を比較する。
                const auto* gravity = body.Gravity();
                const auto* character = dynamic_cast<const Character*>(leader);
                const auto* support = character ? character->Gravity() : nullptr;
                context.traits["leaderGroundDrop"] = distance >= 0 && gravity && gravity->HasGroundPose()
                    && support && support->HasGroundPose() ? gravity->GetGroundY() - support->GetGroundY() : 0.f;
            }
            const bool blocked = context.traits.at("routeBlocked") > 0.f;
            regrouping = distance < 0 || distance > (regrouping ? distances.returnDistance : distances.maxLeaderDistance) ||
                         (regrouping && blocked);
            if (regrouping)
            {
                context.target = {};
            }
        }
        if (ally ? !regrouping : targeting == character::EnemyTargeting::PlayerTeam)
        {
            auto valid = [&](const TargetHandle& handle, float range) {
                auto* actor = dynamic_cast<Character*>(handle.Resolve());
                return ValidActionTarget(actor) && (ally ? actor->IsEnemyTeamBody() : actor->IsPlayerTeamBody()) && GetDistanceXZ(body, actor->GetPosition()) < range;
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
        context.traits["meleeReach"] = ValidActionTarget(target) ? MeleeReachFor(body, *target, context.tuning.combat) : 0.f;
    };
}

} // namespace toy::kit::runtime
