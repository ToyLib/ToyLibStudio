#include "KitCharacter/CharacterRegistry.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {
namespace {
bool Valid(const Prefab* target)
{
    return target && target->IsActive() && !target->IsDefeated();
}
} // namespace

// Behavior は目的を要求し、Action が方向・距離・クリップを決定する。
// 位置と姿勢の更新は MovementUtil / Character を通して移動コンポーネントに渡す。
void CharacterRegistry::MovementActions(const CharacterDesc& data)
{
    const int idle = data.role == CharacterRole::Player ? data.ResolvePlayerMotions().idle : data.motions.idle;
    RegisterAction({"ToyKit.FaceTarget", "対象の方向を向く。Agent は turnSpeedDegPerSec に従って旋回を続ける",
        [](Character& actor, const ActionRequest& request) {
            if (!Valid(request.target))
            {
                return false;
            }
            FaceTowardPointXZ(actor, request.target->GetPosition());
            return true;
        }});
    RegisterAction({"ToyKit.Patrol", "配置した経路を巡回する", {}, false, false, "Patrol"});
    RegisterAction({"ToyKit.Flee", "対象に背を向けて逃げる。Agent は逃走方向との角度差が60度以内で走り出す", [clip = data.motions.flee]
        (Character& actor, const ActionRequest& r) {
            if (!Valid(r.target) || r.dt <= 0)
            {
                return false;
            }
            if (FleeFromPointXZ(actor, r.target->GetPosition(), r.State().fleeSpeed, r.dt))
            {
                actor.PlayAnimation(clip);
            }
            return true;
        }, false, false, {}, false, {{"Movement"}}});
    const int walk = data.role == CharacterRole::Player ? data.ResolvePlayerMotions().run : data.motions.wander;
    // NPC も遊びや観察で回り込めるようにする。戦闘用クリップがない役割では歩行を使う。
    const int strafe = data.role == CharacterRole::Enemy || data.role == CharacterRole::Companion
        ? data.motions.strafe : walk;
    RegisterAction({"ToyKit.Strafe", "対象の周りを横移動する (x の符号が左右)",
        [strafe](Character& body, const ActionRequest& r) {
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
            const auto destination = center + Vector3(v.x * c - v.z * s, v.y, v.x * s + v.z * c);
            MoveByXZ(body, destination - body.GetPosition());
            FaceTowardPointXZ(body, center);
            body.PlayAnimation(strafe);
            return true;
        }, false, false, {}, true, {{"Movement"}}});

    const int run = data.role == CharacterRole::Player ? walk : data.motions.chase;
    RegisterAction({"ToyKit.RunToTarget", "指定した停止距離まで対象に向かって走る",
        [run, idle](Character& body, const ActionRequest& r) {
            const float speed = r.offset.speed, stop = r.offset.stopDistance == -1 ? 2.f : r.offset.stopDistance;
            if (!Valid(r.target) || !(r.dt > 0) || !std::isfinite(speed) || speed <= 0 ||
                !std::isfinite(stop) || stop < 0)
            {
                return false;
            }
            const auto goal = r.target->GetPosition();
            FaceTowardPointXZ(body, goal);
            MoveTowardPointXZ(body, goal, speed, r.dt, stop);
            body.PlayAnimation(GetDistanceXZ(body, goal) <= stop ? idle : run);
            return true;
        }, false, false, {}, false, {{"Movement"}}});
    // 戦闘の射程とは独立に、対象を向いたまま指定した間合いまで前進・後退する。
    RegisterAction({"ToyKit.AdjustDistance", "対象との距離を stopDistance まで調整する (speed 指定可)",
        [walk, idle](Character& actor, const ActionRequest& r) {
            const float speed = r.offset.speed;
            const float stop = r.offset.stopDistance == -1 ? 2.f : r.offset.stopDistance;
            if (!Valid(r.target) || !(r.dt > 0) ||
                !std::isfinite(speed) || speed <= 0 || !std::isfinite(stop) || stop < 0)
            {
                return false;
            }
            const auto& goal = r.target->GetPosition();
            const float gap = stop - GetDistanceXZ(actor, goal);
            const float step = speed * r.dt;
            const auto away = DirectionAwayFromPointXZ(actor, goal);
            MoveByXZ(actor, away * std::clamp(gap, -step, step));
            FaceTowardPointXZ(actor, goal);
            actor.PlayAnimation(std::abs(gap) <= step ? idle : walk);
            return true;
        }, false, false, {}, false, {{"Movement"}}});
    RegisterAction({"ToyKit.WalkToOffset", "配置位置からの相対座標へ歩く (Tick)",
        [walk, idle](Character& actor, const ActionRequest& r) {
            const auto& p = r.offset;
            if (!(r.dt > 0 && p.speed > 0) || !std::isfinite(p.x) || !std::isfinite(p.z) ||
                !std::isfinite(p.speed) || actor.IsPlayingAnimationOnce())
            {
                return false;
            }
            const bool arrived = actor.WalkToward(r.home + Vector3(p.x, 0, p.z), p.speed, r.dt);
            actor.PlayAnimation(arrived ? idle : walk);
            return true;
        }, false, false, {}, true, {{"Movement"}}});
}

void CharacterRegistry::CombatMovementActions(const CharacterDesc& data)
{
    const auto clips = data.motions;
    if (data.role == CharacterRole::Companion)
    {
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
                MoveTowardPointXZ(body, goal, r.State().followSpeed, r.dt, limit);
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
            const float reach = r.State().combat.AttackStartRange(body.MeleeReach(r.target->GetBodyCollider()));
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
            const bool moving = FleeFromPointXZ(body, r.target->GetPosition(), r.State().combat.retreatSpeed, r.dt);
            body.PlayAnimation(moving ? clips.retreat : clips.idle);
            return true;
        }, false, false, {}, false, {{"Movement"}}});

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
}
} // namespace toy::kit::runtime
