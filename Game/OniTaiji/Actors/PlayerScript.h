#pragma once

#include "KitCharacter/CharacterCombat.h"
#include "KitScript/LuaBehavior.h"
#include <cmath>

namespace onitaiji {

enum class PlayerAction { None, Slash, Heal, Fire };
struct InputCommand { const char* name; PlayerAction action; const char* description; };
inline constexpr InputCommand InputCommands[] = {
    {"slash", PlayerAction::Slash, "斬撃。対象が必要"},
    {"fire", PlayerAction::Fire, "火球。対象が必要"},
    {"heal", PlayerAction::Heal, "自身を回復"},
    {"release", PlayerAction::None, "ロック解除。ヒットストップ中も可能"},
};

struct PlayerSettings { float maxMp, animationSpeed; };
struct CombatState
{
    int hp, maxHp;
    float mp, maxMp;
    bool magicReady;
};
struct AttackPlan
{
    toy::kit::AttackTiming timing;
    float mpCost = 0;
    float cooldown = 0;
    int heal = 0;
    int clip = -1;
    bool trail = false;
};

inline PlayerSettings ReadPlayerSettings(toy::kit::LuaBehavior& script, PlayerSettings fallback)
{
    auto next = fallback;
    auto result = script.Call("onPlayerStart", {}, [&](const toy::kit::LuaResult& value) {
        return value.Field("maxMp", next.maxMp) && next.maxMp > 0 &&
               value.Field("animationSpeed", next.animationSpeed) && next.animationSpeed > 0;
    });
    return result == toy::kit::LuaBehavior::CallStatus::Success ? next : fallback;
}

// false は技の見送り。未定義・エラーなら途中まで読んだ値を破棄し既定の技を使う。
inline bool PlanAttack(toy::kit::LuaBehavior& script, const char* action, const CombatState& stats, AttackPlan& plan)
{
    const toy::kit::LuaTable snapshot{{"hp", stats.hp}, {"maxHp", stats.maxHp},
        {"mp", stats.mp}, {"maxMp", stats.maxMp}, {"magicReady", stats.magicReady}};
    auto next = plan;
    bool cancel = false;
    auto result = script.Call("onAttack", {std::string(action), snapshot}, [&](const toy::kit::LuaResult& value) {
        cancel = value.IsFalse();
        if (cancel) return true;
        auto& timing = next.timing;
        return value.Field("hitStart", timing.hitStart) && value.Field("hitEnd", timing.hitEnd) &&
               timing.hitStart >= 0 && timing.hitStart < timing.hitEnd && timing.hitEnd <= 1 &&
               value.Field("range", timing.attackRange) && timing.attackRange >= 0 &&
               value.Field("approach", timing.maxApproach) && timing.maxApproach >= 0 &&
               value.Field("mpCost", next.mpCost) && next.mpCost >= 0 &&
               value.Field("cooldown", next.cooldown) && next.cooldown >= 0 &&
               value.Field("heal", next.heal, 0) && value.Field("clip", next.clip, 0) &&
               value.Field("trail", next.trail);
    });
    if (result != toy::kit::LuaBehavior::CallStatus::Success) return true;
    if (cancel) return false;
    plan = next;
    return true;
}

inline float MpRegen(toy::kit::LuaBehavior& script, float dt, float mp, float maxMp, float fallback)
{
    float amount = 0;
    auto result = script.Call("onMpRegen", {dt, mp, maxMp}, [&](const toy::kit::LuaResult& value) {
        return value.Number(amount) && amount >= 0;
    });
    return result == toy::kit::LuaBehavior::CallStatus::Success ? amount : fallback;
}

struct ProjectileRequest { std::string name; float speed; int damage; };
struct PlayerEffects
{
    std::optional<ProjectileRequest> projectile;
    std::string effect;
};

inline const PlayerEffects& Effects(const toy::kit::LuaBehavior::Reaction& response)
{
    static const PlayerEffects empty;
    auto* effects = std::any_cast<PlayerEffects>(&response.game);
    return effects ? *effects : empty;
}

inline void RequestProjectile(toy::kit::LuaContext& context, std::string name, float speed, int damage)
{
    if (!std::isfinite(speed) || speed <= 0 || damage < 0)
        throw std::invalid_argument("Invalid projectile speed or damage");
    context.Response<PlayerEffects>().projectile = ProjectileRequest{std::move(name), speed, damage};
}

inline toy::kit::LuaAPIRegistry PlayerAPI()
{
    using Callback = toy::kit::LuaAPIRegistry::Callback;
    toy::kit::LuaAPIRegistry api;
    for (const auto& command : InputCommands) api.Action(command.name, command.description);
    api.Add("fireBall", {"speed", "damage"}, "火球を予約。速度は正、ダメージは 0 以上。",
            "onFire", "self.game:fireBall(25, 6)",
            [](toy::kit::LuaContext& context, float speed, int damage) {
                RequestProjectile(context, "FireBall", speed, damage);
            }, Callback::Notify);
    api.Add("spawnProjectile", {"name", "speed", "damage"}, "onFire で火球を予約。速度は正、ダメージは 0 以上。",
            "", "self.game:spawnProjectile(\"FireBall\", 25, 6)", RequestProjectile, Callback::Notify);
    api.AliasOnSelf("spawnProjectile");
    api.Add("playEffect", {"name"}, "onHeal で回復の光を表示。", "", "self.game:playEffect(\"Heal\")",
            [](toy::kit::LuaContext& context, std::string name) {
                context.Response<PlayerEffects>().effect = std::move(name);
            }, Callback::Notify);
    api.AliasOnSelf("playEffect");
    auto event = [&](Callback callback, std::string name, std::string args, std::string description, std::string body = {}) {
        auto signature = name + "(self" + args + ")";
        api.Event(name, signature, description, "function " + signature + "\n" + body + "end", callback);
    };
    event(Callback::Game, "onPlayerStart", "", "初期設定 {maxMp, animationSpeed} を返す。省略時は既定値",
          "    return {maxMp = 100, animationSpeed = 1.5}\n");
    event(Callback::Game, "onAttack", ", action, stats", "slash / fire / heal の技設定を返す。false で見送り。"
          "stats は hp, maxHp, mp, maxMp, magicReady。設定は hitStart, hitEnd, range, approach, clip, trail, mpCost, cooldown, heal。",
          "    if stats.hp <= 0 then return false end\n    return {}\n");
    event(Callback::Game, "onMpRegen", ", dt, mp, maxMp", "生存中の今回の MP 回復量を返す", "    return math.min(dt * 4, maxMp - mp)\n");
    event(Callback::Notify, "onAttackActive", ", clip", "攻撃判定開始。false で魔法を中止");
    event(Callback::Notify, "onAttackHit", ", damage, remainingHp", "命中時のダメージと相手の残り HP");
    event(Callback::Notify, "onAttackReceived", ", damage", "被弾時の攻撃値");
    event(Callback::Notify, "onDefeated", "", "自分の敗北");
    event(Callback::Notify, "onSlash", "", "斬撃開始");
    event(Callback::Notify, "onHealCast", "", "回復詠唱");
    event(Callback::Notify, "onFireCast", "", "火球詠唱");
    event(Callback::Notify, "onProjectileHit", "", "火球命中");
    event(Callback::Notify, "onFire", "", "火球発動。false で生成を中止", "    self.game:fireBall(25, 6)\n");
    event(Callback::Notify, "onHeal", ", amount", "回復後。false で光を非表示");
    return api;
}

} // namespace onitaiji
