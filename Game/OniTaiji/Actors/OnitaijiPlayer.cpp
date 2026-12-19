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
    mBody->OnAttackReceived().Connect([this](const toy::kit::AttackReceivedEvent& hit)
    {
        HandleAttackReceived(hit);
    });

    mBody->OnAttackActive().Connect([this](const toy::kit::AttackActiveEvent& e)
    {
        const auto response = mScript.Notify("onAttackActive", {e.clipIndex});
        if (response && !response->proceed) mSpells.Begin(Spell::None);
        else mSpells.Activate(e.clipIndex);
    });
}

//-----------------------------------------------------------------------------
void PlayerControlBehavior::OnUpdate(toy::kit::Prefab& /*body*/, float deltaTime)
{
    mScript.OnUpdate(*mBody, deltaTime);
    mMagicCooldown.Update(deltaTime);

    if (const auto amount = mSpells.TakeHeal())
    {
        CastHealNow(*amount);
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
    if (!mBody->IsDefeated() && deltaTime > 0)
        mMp.Restore(mScript.MpRegen(deltaTime, mMp.Value(), mMp.Max(), 4.f * deltaTime));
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
    const auto response = mScript.Notify("onAttackHit", {hit.damage, hit.remainingHp});
    mBody->StartHitStop(response && response->hitStop ? *response->hitStop : 0.08f);
    toy::kit::PlaySE(mApp, toy::Mount::Studio, "SE/Attack.wav");
#ifndef NDEBUG
    std::cout << "[OnitaijiPlayer] Hit: " << hit.damage
              << " damage, remaining HP: " << hit.remainingHp << '\n';
#endif
}

//-----------------------------------------------------------------------------
void PlayerControlBehavior::HandleAttackReceived([[maybe_unused]] const toy::kit::AttackReceivedEvent& hit)
{
    const auto response = mScript.Notify("onAttackReceived", {hit.attackDamage});
    if (response && response->hitStop) mBody->StartHitStop(*response->hitStop);
#ifndef NDEBUG
    std::cout << "[OnitaijiPlayer] Received attack: " << hit.attackDamage << '\n';
#endif
}

//-----------------------------------------------------------------------------
void PlayerControlBehavior::Attack(PlayerAction action)
{
    if (action != PlayerAction::Heal && !mBody->TryLockOnTarget()) return;
    const auto plan = PrepareAttack(action, mScript, mBody->GetHp(), mBody->GetMaxHp(), mMp, mMagicCooldown);
    if (!plan) return;
    if (action == PlayerAction::Heal)
    {
        mSpells.Begin(Spell::Heal, plan->heal);
        mBody->PlayAttack(SpellRequests::HealClip, mMotions.idle, plan->timing);
        toy::kit::PlaySE(mApp, toy::Mount::ToyKit, "SE/Cast.wav", {.volume = 0.5f});
        return;
    }
    if (action == PlayerAction::Slash)
    {
        mSpells.Begin(Spell::None);
        mBody->PlayAttack(mMotions.attack, mMotions.idle, plan->timing, toy::AnimFlags::Trail);
        toy::kit::PlaySE(mApp, toy::Mount::Studio, "SE/Shake.wav", {.volume = 0.5f});
    }
    else if (action == PlayerAction::Fire)
    {
        // 飛び道具: 近接判定は出さず、hitStart の時点で OnAttackActive を受けて撃つ。
        const auto* target = mBody->GetLockedTarget();
        mCastTargetId = toy::kit::Prefab::TargetId(target);
        FaceTowardPointXZ(*mBody, target->GetCenterPosition());
        mSpells.Begin(Spell::Fire);
        mBody->PlayAttack(SpellRequests::FireClip, mMotions.idle, plan->timing, toy::AnimFlags::Trail);
        toy::kit::PlaySE(mApp, toy::Mount::ToyKit, "SE/FireCast.wav", {.volume = 0.5f});
    }
}

//-----------------------------------------------------------------------------
void PlayerControlBehavior::OnDefeated()
{
    mSpells.Cancel();
    mScript.Notify("onDefeated");
    mBody->SetAnimationSpeed(1.0f);
    StandardPlayerBehavior::OnDefeated();
}

//-----------------------------------------------------------------------------
void PlayerControlBehavior::CastHealNow(int amount)
{
    mBody->Heal(std::min(amount, mBody->GetMaxHp() - mBody->GetHp()));
    mHealEffect = std::make_unique<HealEffect>(mApp, mBody->GetPosition());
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
