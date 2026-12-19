#pragma once

#include "KitCharacter/Control/PlayerControls.h"
#include "KitScript/LuaBehavior.h"
#include <utility>

namespace onitaiji {

enum class PlayerAction { None, Slash, Heal, Fire };

// L2 中の B は剣に使う。対象変更は移動モーションの選択後、攻撃より前に行う。
PlayerAction HandlePlayerInput(auto& body, const auto& input, const toy::kit::character::PlayerMotions& motions,
                               toy::kit::LuaBehavior* script = nullptr)
{
    using toy::Button;
    using namespace toy::kit::character;
    if (body.IsDefeated()) return PlayerAction::None;
    if (!body.IsHitStopping()) body.SetAnimationSpeed(1.5f);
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

enum class Spell { None, Heal, Fire };

// Actor 更新中は予約だけ行う。死亡時は詠唱中と発動待ちの両方を取り消す。
class SpellRequests
{
public:
    static constexpr int HealClip = 14;
    static constexpr int FireClip = 15;

    void Begin(Spell spell) { mCasting = spell; }
    void Activate(int clip)
    {
        if (mCasting == Spell::Fire && clip == FireClip) mFire = true;
        if (mCasting == Spell::Heal && clip == HealClip) mHeal = true;
        mCasting = Spell::None;
    }
    bool TakeFire() { return std::exchange(mFire, false); }
    bool TakeHeal() { return std::exchange(mHeal, false); }
    void Cancel() { *this = {}; }

private:
    Spell mCasting = Spell::None;
    bool mFire = false;
    bool mHeal = false;
};

} // namespace onitaiji
