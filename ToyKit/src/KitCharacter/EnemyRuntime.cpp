#include "KitCharacter/AttackAction.h"
#include "KitCharacter/Behavior/CombatBehavior.h"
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
        if (attack && ctx.Inspect(attack).status == ActionStatus::Running)
        {
            return;
        }
        attack = 0;
        const auto* target = ctx.target.Resolve();
        if (!Valid(target))
        {
            return;
        }
        if (GetDistanceXZ(ctx.body, target->GetPosition()) > ctx.traits.at("meleeReach"))
        {
            ctx.Request("ToyKit.Chase");
        }
        else if (cooldown > 0)
        {
            ctx.Request("ToyKit.Observe");
        }
        else
        {
            const auto result = ctx.Start("ToyKit.Melee");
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

// 敵の戦闘設定をもとに、追跡や攻撃中に要求できるアクションを登録する。
void CharacterRegistry::CombatActions(const CharacterDesc& data)
{
    const auto clips = data.motions;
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
        RegisterAction({"ToyKit.FollowLeader", "リーダーの停止距離まで走る",
            [clips, stop = character::CompanionDesc{}.stopDistance](Character& body, const ActionRequest& r) {
                if (!Valid(r.leader) || r.dt <= 0)
                {
                    return false;
                }
                const auto& goal = r.leader->GetPosition();
                FaceTowardPointXZ(body, goal);
                const float distance = r.offset.stopDistance;
                if (!std::isfinite(distance) || (distance < 0 && distance != -1))
                {
                    return false;
                }
                const float limit = distance < 0 ? stop : distance;
                const float remaining = GetDistanceXZ(body, goal) - limit;
                if (remaining > 0)
                {
                    MoveTowardPointXZ(body, goal, r.State().followSpeed, std::min(r.dt, remaining / r.State().followSpeed), limit);
                }
                body.PlayAnimation(clips.chase);
                return true;
            }, false, false, {}, false, {{"Movement"}}});
    }

    RegisterAction({"ToyKit.Chase", "近接攻撃の間合いまで追う",
        [clips](Character& body, const ActionRequest& r) {
            if (!Valid(r.target) || r.dt <= 0)
            {
                return false;
            }
            const auto& goal = r.target->GetPosition();
            const float reach = Reach(body, *r.target, r.State().combat);
            MoveTowardPointXZ(body, goal, r.State().combat.moveSpeed, r.dt, reach);
            FaceTowardPointXZ(body, goal);
            body.PlayAnimation(GetDistanceXZ(body, goal) <= reach ? clips.idle : clips.chase);
            return true;
        }, false, false, {}, false, {{"Movement"}}});

    RegisterAction({"ToyKit.Retreat", "戦闘対象から離脱する",
        [clips](Character& body, const ActionRequest& r) {
            if (!Valid(r.target) || r.dt <= 0)
            {
                return false;
            }
            auto dir = DirectionAwayFromPointXZ(body, r.target->GetPosition());
            FaceDirectionXZ(body, dir);
            MoveInDirectionXZ(body, dir, r.State().combat.retreatSpeed, r.dt);
            body.PlayAnimation(clips.retreat);
            return true;
        }, false, false, {}, false, {{"Movement"}}});

    RegisterAction({"ToyKit.Strafe", "対象の周りを横移動する (x の符号が左右)",
        [clips](Character& body, const ActionRequest& r) {
            if (!Valid(r.target) || r.dt <= 0)
            {
                return false;
            }
            const auto center = r.target->GetPosition();
            const auto v = body.GetPosition() - center;
            const float radius = GetDistanceXZ(body, center);
            if (radius < .1f)
            {
                return false;
            }
            const float angle = (r.offset.x < 0 ? -1 : 1) * r.State().combat.strafeSpeed * r.dt / radius;
            const float c = std::cos(angle), s = std::sin(angle);
            body.SetPosition(center + Vector3(v.x * c - v.z * s, v.y, v.x * s + v.z * c));
            FaceTowardPointXZ(body, center);
            body.PlayAnimation(clips.strafe);
            return true;
        }, false, false, {}, true, {{"Movement"}}});

    RegisterAction({"ToyKit.Alert", "対象を警戒する",
        [clips](Character& body, const ActionRequest& r) {
            if (!Valid(r.target))
            {
                return false;
            }
            FaceTowardPointXZ(body, r.target->GetPosition());
            body.PlayAnimation(clips.alert);
            return true;
        }});
    RegisterAction({"ToyKit.Observe", "対象に向き直り様子を見る",
        [clips](Character& body, const ActionRequest& r) {
            if (!Valid(r.target))
            {
                return false;
            }
            FaceTowardPointXZ(body, r.target->GetPosition());
            body.PlayAnimation(clips.combatObserve);
            return true;
        }});
    RegisterAction({"ToyKit.ReturnHome", "出現地点に戻る",
        [clips](Character& body, const ActionRequest& r) {
            if (r.dt <= 0)
            {
                return false;
            }
            body.PlayAnimation(body.WalkToward(r.home, 3.f, r.dt) ? clips.idle : clips.returnHome);
            return true;
        }, false, false, {}, false, {{"Movement"}}});

    ActionSpec melee{"ToyKit.Melee", "間合いと踏み込みを確認して攻撃", {}};
    melee.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
    melee.canStart = [](const Character& body, const ActionRequest& r) {
        return Valid(r.target) && GetDistanceXZ(body, r.target->GetPosition()) <= Reach(body, *r.target, r.State().combat);
    };
    melee.create = [clips] {
        return std::make_unique<AttackAction>(AttackSpec{clips.attack, clips.idle, {0.f, 1.f}, false, AnimFlags::None, true, true});
    };
    RegisterAction(std::move(melee));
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
