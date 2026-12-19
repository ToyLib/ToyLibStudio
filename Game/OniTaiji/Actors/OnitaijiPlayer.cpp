#include "KitStudio/StudioPaths.h"
#include "OnitaijiPlayer.h"
#include "KitCharacter/CharacterFactory.h"
#include "FireBall.h"
#include "Asset/AssetManager.h"
#include "HealEffect.h"
#include "KitCore/Audio.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/ColliderComponent.h"

#include <algorithm>
#include <iostream>
#include <vector>

namespace onitaiji {

//-----------------------------------------------------------------------------
PlayerControlBehavior::PlayerControlBehavior(toy::Application* app, const toy::kit::character::PlayerMotions& motions)
    : StandardPlayerBehavior(motions, false), mApp(app),
      mScript(app->GetAssetManager()->ResolvePath(toy::Mount::Assets, "Scripts/Player.lua")) {}

//-----------------------------------------------------------------------------
PlayerControlBehavior::~PlayerControlBehavior() = default;

//-----------------------------------------------------------------------------
void PlayerControlBehavior::OnPlayerStart()
{
    mScript.OnStart(*mBody);
    mBody->OnAttackHit().Connect([this](const toy::kit::AttackHitEvent& hit)
    {
        HandleAttackHit(hit);
    });
    mBody->OnAttackReceived().Connect(HandleAttackReceived);

    mBody->OnAttackActive().Connect([this](const toy::kit::AttackActiveEvent& e)
    {
        mSpells.Activate(e.clipIndex);
    });
}

//-----------------------------------------------------------------------------
void PlayerControlBehavior::OnUpdate(toy::kit::Prefab& /*body*/, float deltaTime)
{
    mScript.OnUpdate(*mBody, deltaTime);
    mMagicCooldown.Update(deltaTime);

    if (mSpells.TakeHeal())
    {
        CastHealNow(kHealAmount);
    }
    if (mHealEffect)
    {
        mHealEffect->Update(mBody->GetPosition());
        if (mHealEffect->IsFinished()) mHealEffect.reset();
    }

    if (mSpells.TakeFire())
    {
        ShootFireBall();
    }

    for (auto& ball : mFireBalls)
    {
        if (ball->Update(deltaTime, mBody->GetLockedTarget()))
        {
            toy::kit::PlaySE(mApp, toy::Mount::ToyKit, "SE/Hit.wav");
        }
    }
    std::erase_if(mFireBalls, [](const auto& ball) { return ball->IsFinished(); });

    // MP は時間で回復する。倒れている間は回復しない。
    if (!mBody->IsDefeated()) mMp.Restore(kMpRegenPerSec * deltaTime);
}

//-----------------------------------------------------------------------------
void PlayerControlBehavior::OnInput(toy::kit::Prefab& /*body*/, const toy::InputState& state)
{
    const auto action = HandlePlayerInput(*mBody, state, mMotions, &mScript);
    if (action != PlayerAction::None) Attack(action);
}

//-----------------------------------------------------------------------------
void PlayerControlBehavior::HandleAttackHit([[maybe_unused]] const toy::kit::AttackHitEvent& hit)
{
    mBody->StartHitStop(0.08f);
    toy::kit::PlaySE(mApp, toy::Mount::Studio, "SE/Attack.wav");
#ifndef NDEBUG
    std::cout << "[OnitaijiPlayer] Hit: " << hit.damage
              << " damage, remaining HP: " << hit.remainingHp << '\n';
#endif
}

//-----------------------------------------------------------------------------
void PlayerControlBehavior::HandleAttackReceived([[maybe_unused]] const toy::kit::AttackReceivedEvent& hit)
{
#ifndef NDEBUG
    std::cout << "[OnitaijiPlayer] Received attack: " << hit.attackDamage << '\n';
#endif
}

//-----------------------------------------------------------------------------
void PlayerControlBehavior::Attack(PlayerAction action)
{
    // 回復魔法はロックしていなくても使える。
    if (action == PlayerAction::Heal)
    {
        CastHeal();
        return;
    }
    if (!mBody->TryLockOnTarget()) return;
    if (action == PlayerAction::Slash)
    {
        mSpells.Begin(Spell::None);
        mBody->PlayAttack(mMotions.attack, mMotions.idle, { 0.30f, 0.55f, 3.0f, 2.5f }, toy::AnimFlags::Trail);
        toy::kit::PlaySE(mApp, toy::Mount::Studio, "SE/Shake.wav", {.volume = 0.5f});
    }
    else if (action == PlayerAction::Fire)
    {
        if (!TryUseMagic(kFireMpCost, kFireCooldownSec)) return;

        // 飛び道具: 近接判定は出さず、hitStart の時点で OnAttackActive を受けて撃つ。
        const auto* target = mBody->GetLockedTarget();
        mCastTargetId = toy::kit::Prefab::TargetId(target);
        FaceTowardPointXZ(*mBody, target->GetCenterPosition());
        mSpells.Begin(Spell::Fire);
        mBody->PlayAttack(SpellRequests::FireClip, mMotions.idle, { 0.35f, 0.55f, 0.0f, 0.0f, 1.0f, false }, toy::AnimFlags::Trail);
        toy::kit::PlaySE(mApp, toy::Mount::ToyKit, "SE/FireCast.wav", {.volume = 0.5f});
    }
}

//-----------------------------------------------------------------------------
void PlayerControlBehavior::OnDefeated()
{
    mSpells.Cancel();
    mBody->SetAnimationSpeed(1.0f);
    StandardPlayerBehavior::OnDefeated();
}

//-----------------------------------------------------------------------------
void PlayerControlBehavior::CastHealNow(int amount)
{
    mBody->Heal(amount);
    mHealEffect = std::make_unique<HealEffect>(mApp, mBody->GetPosition());
}

//-----------------------------------------------------------------------------
// 待ち時間は全魔法で共通。長さは直前に使った魔法で決まる。
bool PlayerControlBehavior::TryUseMagic(float mpCost, float cooldownSec)
{
    if (!mMagicCooldown.IsReady() || !mMp.TryConsume(mpCost)) return false;
    mMagicCooldown.Start(cooldownSec);
    return true;
}

//-----------------------------------------------------------------------------
void PlayerControlBehavior::CastHeal()
{
    if (!TryUseMagic(kHealMpCost, kHealCooldownSec)) return;

    // 近接判定は出さず、hitStart の時点で OnAttackActive を受けて回復する。
    mSpells.Begin(Spell::Heal);
    mBody->PlayAttack(SpellRequests::HealClip, mMotions.idle, { 0.35f, 0.55f, 0.0f, 0.0f, 1.0f, false });
    toy::kit::PlaySE(mApp, toy::Mount::ToyKit, "SE/Cast.wav", {.volume = 0.5f});
}

//-----------------------------------------------------------------------------
void PlayerControlBehavior::ShootFireBall()
{
    const Vector3 position = mBody->GetPosition() + mBody->GetForward() * kFireForwardOffset
                           + Vector3(0.0f, kFireHeight, 0.0f);

    // 撃つ前にロックが外れた・切り替わった場合は正面へ直進する。
    const auto* target = mBody->GetLockedTarget();
    if (!mCastTargetId || toy::kit::Prefab::TargetId(target) != mCastTargetId) target = nullptr;
    Vector3 direction = target ? target->GetCenterPosition() - position : mBody->GetForward();
    if (direction.LengthSq() < Math::NearZeroEpsilon) direction = mBody->GetForward();
    direction.Normalize();

    mFireBalls.push_back(std::make_unique<FireBall>(mApp, position, direction, target, *mBody));
}

} // namespace onitaiji
