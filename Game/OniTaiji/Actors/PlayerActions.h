#pragma once

#include "KitCharacter/Control/PlayerControls.h"
#include "PlayerScript.h"
#include "KitGameplay/ResourcePool.h"
#include "KitGameplay/Cooldown.h"
#include <optional>
#include <utility>

namespace onitaiji {

enum class PlayerAction { None, Slash, Heal, Fire };

// L2 中の B は剣に使う。対象変更は移動モーションの選択後、攻撃より前に行う。
PlayerAction HandlePlayerInput(auto& body, const auto& input, const toy::kit::character::PlayerMotions& motions,
                               toy::kit::LuaBehavior* script = nullptr, float animationSpeed = 1.5f)
{
    using toy::Button;
    using namespace toy::kit::character;
    if (body.IsDefeated()) return PlayerAction::None;
    if (!body.IsHitStopping()) body.SetAnimationSpeed(animationSpeed);
    if (script && script->ReadPlayerInput(body, input, motions))
    {
        const auto& command = script->Action();
        if (command == "release") body.ReleaseTarget();
        if (!body.IsMovable() || body.IsHitStopping()) return PlayerAction::None;
        if (command == "heal") return PlayerAction::Heal;
        if (command == "slash") return PlayerAction::Slash;
        if (command == "fire") return PlayerAction::Fire;
        return PlayerAction::None;
    }

    // Lua 未設定・実行失敗時も従来どおり操作できるようにする。
    const bool attacking = input.Down(Button::L2);
    if (!body.IsHitStopping())
    {
        if (body.IsMovable())
        {
            if (input.Pressed(Button::A))
            {
                body.Jump();
                body.PlayAnimationOnce(motions.jump, motions.idle);
            }
            PlayPlayerMovement(body, motions, [] { return false; });
        }
        SelectPlayerTarget(body, input);
        if (attacking && body.IsMovable())
        {
            if (input.Pressed(Button::X)) return PlayerAction::Heal;
            if (input.Pressed(Button::B)) return PlayerAction::Slash;
            if (input.Pressed(Button::Y)) return PlayerAction::Fire;
        }
    }
    if (!attacking && input.Pressed(Button::B)) body.ReleaseTarget();
    return PlayerAction::None;
}

// ロックが必要な技は対象が確定してから呼ぶ。HUD と同じ残量・待ち時間で最終確認する。
inline std::optional<AttackPlan> PrepareAttack(
    PlayerAction action, toy::kit::LuaBehavior& script, int hp, int maxHp,
    toy::kit::ResourcePool& mp, toy::kit::Cooldown& cooldown)
{
    using Plan = AttackPlan;
    const char* name;
    Plan plan{};
    switch (action)
    {
    case PlayerAction::Slash:
        name = "slash";
        plan.timing = {0.30f, 0.55f, 3.f, 2.5f};
        plan.trail = true;
        break;
    case PlayerAction::Fire:
        name = "fire";
        plan = {{0.35f, 0.55f, 0.f, 0.f, 1.f, false}, 10.f, 2.f, 0, 15, true};
        break;
    case PlayerAction::Heal:
        name = "heal";
        plan = {{0.35f, 0.55f, 0.f, 0.f, 1.f, false}, 25.f, 4.f, 30, 14, false};
        break;
    default:
        return std::nullopt;
    }
    if (!PlanAttack(script, name, {hp, maxHp, mp.Value(), mp.Max(), cooldown.IsReady()}, plan))
        return std::nullopt;
    if (action != PlayerAction::Slash || plan.mpCost > 0 || plan.cooldown > 0)
    {
        if (!cooldown.IsReady() || !mp.TryConsume(plan.mpCost)) return std::nullopt;
        cooldown.Start(plan.cooldown);
    }
    return plan;
}

enum class Spell { None, Heal, Fire };

// Actor 更新中は予約だけ行う。死亡時は詠唱中と発動待ちの両方を取り消す。
class SpellRequests
{
public:
    void Begin(Spell spell, int clip, int heal = 0)
    {
        mCasting = spell;
        mClip = clip;
        mCastHeal = heal;
    }
    bool Matches(int clip) const { return clip >= 0 && clip == mClip; }
    void Activate(int clip)
    {
        if (!Matches(clip)) return;
        if (mCasting == Spell::Fire) mFire = true;
        if (mCasting == Spell::Heal) mHeal = mCastHeal;
        mCasting = Spell::None;
        mClip = -1;
    }
    bool TakeFire() { return std::exchange(mFire, false); }
    std::optional<int> TakeHeal() { return std::exchange(mHeal, std::nullopt); }
    void Cancel() { *this = {}; }

private:
    Spell mCasting = Spell::None;
    int mClip = -1;
    bool mFire = false;
    int mCastHeal = 0;
    std::optional<int> mHeal;
};

} // namespace onitaiji
