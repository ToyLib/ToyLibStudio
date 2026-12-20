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
} // namespace

void CharacterRegistry::CombatActions(const character::CharacterData& data)
{
    const auto clips = data.motions;
    const auto style = data.behavior.personality;
    const auto range = data.behavior.disengageDistance;
    conditions.emplace("ToyKit.TargetSeen", [range](const Observation& o) {
        return Valid(o.target) && GetDistanceXZ(o.body, o.target->GetPosition()) < range && o.body.CanSee(*o.target);
    });
    conditions.emplace("ToyKit.Attacked", [](const Observation& o) { return o.attacked && Valid(o.target); });
    conditions.emplace("ToyKit.TargetLost", [range](const Observation& o) {
        return !Valid(o.target) || GetDistanceXZ(o.body, o.target->GetPosition()) >= range;
    });
    conditions.emplace("ToyKit.AtHome", [](const Observation& o) { return GetDistanceXZ(o.body, o.home) <= .1f; });

    if (data.role == character::CharacterRole::Companion)
    {
        RegisterAction({"ToyKit.FollowLeader", "リーダーの停止距離まで走る",
            [clips, style, stop = character::CompanionDesc{}.stopDistance](Character& body, const ActionRequest& r) {
                if (!Valid(r.leader) || r.dt <= 0) return false;
                const auto& goal = r.leader->GetPosition();
                FaceTowardPointXZ(body, goal);
                const float distance = r.offset.stopDistance;
                if (!std::isfinite(distance) || (distance < 0 && distance != -1)) return false;
                const float limit = distance < 0 ? stop : distance;
                const float remaining = GetDistanceXZ(body, goal) - limit;
                if (remaining > 0)
                    MoveTowardPointXZ(body, goal, style.moveSpeed, std::min(r.dt, remaining / style.moveSpeed), limit);
                body.PlayAnimation(clips.chase);
                return true;
            }, false, false, {}, false, {{"Movement"}}});
    }

    RegisterAction({"ToyKit.Chase", "近接攻撃の間合いまで追う", [style, clips](Character& body, const ActionRequest& r) {
        if (!Valid(r.target) || r.dt <= 0) return false;
        const auto& goal = r.target->GetPosition();
        const float reach = Reach(body, *r.target, style);
        MoveTowardPointXZ(body, goal, style.moveSpeed, r.dt, reach);
        FaceTowardPointXZ(body, goal);
        body.PlayAnimation(GetDistanceXZ(body, goal) <= reach ? clips.idle : clips.chase);
        return true;
    }, false, false, {}, false, {{"Movement"}}});

    RegisterAction({"ToyKit.Retreat", "戦闘対象から離脱する", [style, clips](Character& body, const ActionRequest& r) {
        if (!Valid(r.target) || r.dt <= 0) return false;
        auto dir = DirectionAwayFromPointXZ(body, r.target->GetPosition());
        FaceDirectionXZ(body, dir);
        MoveInDirectionXZ(body, dir, style.retreatSpeed, r.dt);
        body.PlayAnimation(clips.retreat);
        return true;
    }, false, false, {}, false, {{"Movement"}}});

    RegisterAction({"ToyKit.Strafe", "対象の周りを横移動する (x の符号が左右)", [style, clips](Character& body, const ActionRequest& r) {
        if (!Valid(r.target) || r.dt <= 0) return false;
        const auto center = r.target->GetPosition();
        const auto v = body.GetPosition() - center;
        const float radius = GetDistanceXZ(body, center);
        if (radius < .1f) return false;
        const float angle = (r.offset.x < 0 ? -1 : 1) * style.strafeSpeed * r.dt / radius;
        const float c = std::cos(angle), s = std::sin(angle);
        body.SetPosition(center + Vector3(v.x * c - v.z * s, v.y, v.x * s + v.z * c));
        FaceTowardPointXZ(body, center);
        body.PlayAnimation(clips.strafe);
        return true;
    }, false, false, {}, true, {{"Movement"}}});

    RegisterAction({"ToyKit.Alert", "対象を警戒する", [clips](Character& body, const ActionRequest& r) {
        if (!Valid(r.target)) return false;
        FaceTowardPointXZ(body, r.target->GetPosition());
        body.PlayAnimation(clips.alert);
        return true;
    }});
    RegisterAction({"ToyKit.Observe", "対象に向き直り様子を見る", [clips](Character& body, const ActionRequest& r) {
        if (!Valid(r.target)) return false;
        FaceTowardPointXZ(body, r.target->GetPosition());
        body.PlayAnimation(clips.combatObserve);
        return true;
    }});
    RegisterAction({"ToyKit.ReturnHome", "出現地点に戻る", [clips](Character& body, const ActionRequest& r) {
        if (r.dt <= 0) return false;
        body.PlayAnimation(body.WalkToward(r.home, 3.f, r.dt) ? clips.idle : clips.returnHome);
        return true;
    }, false, false, {}, false, {{"Movement"}}});

    ActionSpec melee{"ToyKit.Melee", "間合いと踏み込みを確認して攻撃", {}};
    melee.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
    melee.canStart = [style](const Character& body, const ActionRequest& r) {
        return Valid(r.target) && GetDistanceXZ(body, r.target->GetPosition()) <= Reach(body, *r.target, style);
    };
    melee.create = [clips, style] {
        // A stationary strike keeps its hitbox for the entire clip.
        const auto timing = style.ApproachDistance() > 0
            ? AttackTiming{.30f, .55f, style.attackRange, style.ApproachDistance()}
            : AttackTiming{0.f, 1.f};
        return std::make_unique<AttackAction>(AttackSpec{clips.attack, clips.idle, timing, false, AnimFlags::None, true});
    };
    RegisterAction(std::move(melee));
}

void CharacterRuntime::ConfigureCombat(const character::CharacterData& data, character::EnemyTargeting targeting,
                                      Prefab* player, character::CompanionDesc distances)
{
    const auto& ai = data.behavior;
    for (const auto& p : character::CombatParameters)
        context.traits[std::string("combat.") + p.key] = ai.personality.*p.member;
    context.traits["healthRatio"] = 1.f;
    context.traits["meleeReach"] = 0.f;
    body.PlayAnimation(data.motions.idle);
    auto attacker = std::make_shared<TargetHandle>();
    body.OnDamaged().Connect([this, attacker, clips = data.motions, despawn = data.despawnOnDeath](const DamageEvent& e) {
        body.SetAttackColliderActive(false);
        if (e.remainingHp == 0)
        {
            // SpawnGroup no longer ticks dying actors. Apply death before starting the fade.
            for (const auto& rule : agent.rules)
                if (rule.request.reason == "ToyKit.Defeated" && (rule.from == "*" || rule.from == machine.Current()))
                {
                    if (machine.Apply(rule.request)) reason = rule.request.reason;
                    break;
                }
            body.PlayAnimationOnce(clips.death, -1);
            body.BeginDying(despawn);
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
    const bool ally = data.role == character::CharacterRole::Companion;
    if (ally)
    {
        context.leader = fallback;
        context.traits["leaderDistance"] = -1.f;
        context.traits["companion.followDistance"] = distances.followDistance;
        context.traits["companion.stopDistance"] = distances.stopDistance;
    }
    if (ally || targeting == character::EnemyTargeting::PlayerTeam) context.target = {};
    sense = [this, ally, distances, returning = false, targeting, fallback, attacker, cooldown = 0.f, policy = ai.targeting,
             range = ai.disengageDistance, style = ai.personality](float dt) mutable {
        if (ally)
        {
            const auto* leader = context.leader.Resolve();
            const float distance = Valid(leader) ? GetDistanceXZ(body, leader->GetPosition()) : -1.f;
            context.traits["leaderDistance"] = distance;
            returning = distance < 0 || distance > (returning ? distances.returnDistance : distances.maxLeaderDistance);
            if (returning) context.target = {};
        }
        if (ally ? !returning : targeting == character::EnemyTargeting::PlayerTeam)
        {
            auto valid = [&](const TargetHandle& handle) {
                auto* actor = dynamic_cast<Character*>(handle.Resolve());
                return Valid(actor) && (ally ? actor->IsEnemyTeamBody() : actor->IsPlayerTeamBody()) && GetDistanceXZ(body, actor->GetPosition()) < range;
            };
            if (!valid(context.target)) { context.target = {}; cooldown = 0; }
            cooldown = std::max(0.f, cooldown - dt);
            if (attacked && cooldown == 0 && valid(*attacker) && attacker->Resolve() != context.target.Resolve())
            {
                context.target = *attacker;
                cooldown = policy.switchCooldownSec;
            }
            if (!context.target.Resolve())
            {
                const auto next = ally ? TargetSelector{.policy = policy.policy}.Select(body)
                                       : character::SelectPlayerTeamTarget(body, {}, policy.policy);
                if (valid(next) && (!ally || body.CanSee(*next.Resolve()))) context.target = next;
                else if (!ally && attacked && valid(fallback)) context.target = fallback;
            }
        }
        *attacker = {};
        auto* target = context.target.Resolve();
        context.traits["meleeReach"] = Valid(target) ? Reach(body, *target, style) : 0.f;
        context.traits["healthRatio"] = float(body.GetHp()) / std::max(1, body.GetMaxHp());
    };
}

} // namespace toy::kit::runtime
