#include "KitStudio/StudioPaths.h"
#include "OnitaijiPlayer.h"
#include "KitCharacter/CharacterFactory.h"
#include "FireBall.h"
#include "Asset/AssetManager.h"
#include "HealEffect.h"
#include "KitCore/Audio.h"
#include "Utils/Log.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/ColliderComponent.h"

#include <algorithm>
#include <iostream>
#include <vector>

namespace onitaiji {

namespace {
const bool published = [] {
    PlayerAPI().Publish("OniTaiji");
    using namespace toy::kit::character;
    auto& registry = CharacterStateRegistry::ForGame("OniTaiji", CharacterRole::Player);
    registry.playerFactory = [](toy::Application* app, const PlayerControlDesc& control) {
        return MakePlayerControls(app, control);
    };
    auto field = registry.behaviors.Get("ToyKit.Player");
    field.description = "フィールドの移動・対象選択・技の要求";
    registry.behaviors.Add("OniTaiji.Field", std::move(field));
    return true;
}();
}

//-----------------------------------------------------------------------------
std::unique_ptr<toy::kit::IBehavior> MakePlayerControls(toy::Application* app,
    const toy::kit::character::PlayerControlDesc& control, std::weak_ptr<PlayerCombat>* observer)
{
    auto combat = std::make_shared<PlayerCombat>(app, control.motions);
    if (observer) *observer = combat;
    return std::make_unique<PlayerControlBehavior>(std::move(combat));
}

PlayerCombat::PlayerCombat(toy::Application* app, const toy::kit::character::PlayerMotions& motions)
    : mMotions(motions), mApp(app),
      mScript(app->GetAssetManager()->ResolvePath(toy::Mount::Assets, "Scripts/Player.lua"), PlayerAPI()) {}

//-----------------------------------------------------------------------------
PlayerCombat::~PlayerCombat() = default;

//-----------------------------------------------------------------------------
PlayerCombat::Reaction PlayerCombat::React(
    const char* event, std::initializer_list<int> args, Sound fallback)
{
    auto response = mScript.Notify(event, args);
    Reaction result;
    if (response) result = std::move(*response);
    else if (!fallback.name.empty()) result.sound = std::move(fallback);

    if (result.hitStop) mBody->StartHitStop(*result.hitStop);
    if (result.sound)
    {
        const auto& [name, volume] = *result.sound;
        // Lua にはファイルパスを渡さず、ゲームで使用する音だけを公開する。
        if (name == "Attack" || name == "Shake")
            toy::kit::PlaySE(mApp, toy::Mount::Studio, "SE/" + name + ".wav", {.volume = volume});
        else if (name == "Hit" || name == "Cast" || name == "FireCast")
            toy::kit::PlaySE(mApp, toy::Mount::ToyKit, "SE/" + name + ".wav", {.volume = volume});
        else toy::LogWarn("[OniTaiji] Unknown sound: %s", name.c_str());
    }
    return result;
}

//-----------------------------------------------------------------------------
void PlayerControlBehavior::OnEnter(toy::kit::AgentContext& ctx)
{
    if (!mInitial) return;
    mSingle = !ctx.HasStates();
    mInitial->Start(static_cast<toy::kit::Character&>(ctx.Body()));
    ctx.SetResidentUpdate([combat = std::move(mInitial)](float dt) { combat->Update(dt); });
}

void PlayerControlBehavior::OnInput(toy::kit::Prefab&, const toy::InputState& input)
{
    if (auto combat = mCombat.lock()) combat->Attack(combat->ReadInput(input, mSingle ? &combat->mScript : nullptr));
}

void PlayerControlBehavior::OnLuaInput(toy::kit::LuaBehavior& script, toy::kit::Character&, const toy::InputState& input)
{
    if (auto combat = mCombat.lock()) combat->Attack(combat->ReadInput(input, &script));
}

const toy::kit::Character* PlayerCombat::Body() const
{
    return mBody && mHandle.Resolve() == mBody && mBody->IsActive() ? mBody : nullptr;
}

void PlayerCombat::Start(toy::kit::Character& body)
{
    if (mBody) throw std::logic_error("Player combat already started");
    mBody = &body;
    mHandle = body.GetTargetHandle();
    body.PlayAnimation(mMotions.idle);
    mSubscriptions.push_back(body.OnDamaged().Subscribe([this](const toy::kit::DamageEvent& event) {
        if (event.remainingHp == 0) OnDefeated();
    }));
    mScript.OnStart(*mBody);
    const auto settings = onitaiji::ReadPlayerSettings(mScript, {mMp.Max(), mAnimationSpeed});
    mMp = toy::kit::ResourcePool(settings.maxMp);
    mAnimationSpeed = settings.animationSpeed;
    mSubscriptions.push_back(body.OnAttackHit().Subscribe([this](const toy::kit::AttackHitEvent& hit)
    {
        HandleAttackHit(hit);
    }));
    mSubscriptions.push_back(body.OnAttackReceived().Subscribe([this](const toy::kit::AttackReceivedEvent& hit)
    {
        HandleAttackReceived(hit);
    }));

    mSubscriptions.push_back(body.OnAttackActive().Subscribe([this](const toy::kit::AttackActiveEvent& e)
    {
        if (!mSpells.Matches(e.clipIndex)) return;
        const auto response = React("onAttackActive", {e.clipIndex});
        if (!response.proceed) mSpells.Begin(Spell::None, -1);
        else mSpells.Activate(e.clipIndex);
    }));
}

//-----------------------------------------------------------------------------
void PlayerCombat::Update(float deltaTime)
{
    if (!Body() || deltaTime <= 0) return;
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
        const auto response = React("onFire");
        if (response.proceed)
        {
            const auto& shot = Effects(response).projectile;
            if (!shot) ShootFireBall(25.f, 6);
            else if (shot->name == "FireBall") ShootFireBall(shot->speed, shot->damage);
            else toy::LogWarn("[OniTaiji] Unknown projectile: %s", shot->name.c_str());
        }
    }

    for (auto& ball : mFireBalls)
    {
        if (ball->Update(deltaTime, mBody->GetLockedTarget()))
        {
            React("onProjectileHit", {}, {"Hit", 1.f});
        }
    }
    std::erase_if(mFireBalls, [](const auto& ball) { return ball->IsFinished(); });

    // MP は時間で回復する。倒れている間は回復しない。
    if (!mBody->IsDefeated() && deltaTime > 0)
        mMp.Restore(onitaiji::MpRegen(mScript, deltaTime, mMp.Value(), mMp.Max(), 4.f * deltaTime));
}

//-----------------------------------------------------------------------------
PlayerAction PlayerCombat::ReadInput(const toy::InputState& input, toy::kit::LuaBehavior* script)
{
    return HandlePlayerInput(*mBody, input, mMotions, script, mAnimationSpeed);
}

//-----------------------------------------------------------------------------
void PlayerCombat::HandleAttackHit([[maybe_unused]] const toy::kit::AttackHitEvent& hit)
{
    const auto response = React("onAttackHit", {hit.damage, hit.remainingHp}, {"Attack", 1.f});
    if (!response.hitStop) mBody->StartHitStop(0.08f);
#ifndef NDEBUG
    std::cout << "[OnitaijiPlayer] Hit: " << hit.damage
              << " damage, remaining HP: " << hit.remainingHp << '\n';
#endif
}

//-----------------------------------------------------------------------------
void PlayerCombat::HandleAttackReceived([[maybe_unused]] const toy::kit::AttackReceivedEvent& hit)
{
    React("onAttackReceived", {hit.attackDamage});
#ifndef NDEBUG
    std::cout << "[OnitaijiPlayer] Received attack: " << hit.attackDamage << '\n';
#endif
}

//-----------------------------------------------------------------------------
void PlayerCombat::Attack(PlayerAction action)
{
    if (action == PlayerAction::None || !Body() || !mBody->IsMovable()) return;
    if (action != PlayerAction::Heal && !mBody->TryLockOnTarget()) return;
    const auto plan = PrepareAttack(action, mScript, mBody->GetHp(), mBody->GetMaxHp(), mMp, mMagicCooldown);
    if (!plan) return;
    const int clip = plan->clip >= 0 ? plan->clip : mMotions.attack;
    if (action == PlayerAction::Fire)
    {
        const auto* target = mBody->GetLockedTarget();
        mCastTargetId = toy::kit::Prefab::TargetId(target);
        FaceTowardPointXZ(*mBody, target->GetCenterPosition());
    }
    // 発動通知と照合する番号には、実際に再生するクリップを使う。
    const auto spell = action == PlayerAction::Heal ? Spell::Heal :
                       action == PlayerAction::Fire ? Spell::Fire : Spell::None;
    mSpells.Begin(spell, clip, plan->heal);
    mBody->PlayAttack(clip, mMotions.idle, plan->timing, plan->trail ? toy::AnimFlags::Trail : toy::AnimFlags::None);
    if (spell == Spell::Heal) React("onHealCast", {}, {"Cast", 0.5f});
    else if (spell == Spell::Fire) React("onFireCast", {}, {"FireCast", 0.5f});
    else React("onSlash", {}, {"Shake", 0.5f});
}

//-----------------------------------------------------------------------------
void PlayerCombat::OnDefeated()
{
    mSpells.Cancel();
    React("onDefeated");
    mBody->SetAnimationSpeed(1.0f);
    mBody->SetAttackColliderActive(false);
    mBody->ReleaseTarget();
    mBody->PlayAnimationOnce(mMotions.death, -1);
}

//-----------------------------------------------------------------------------
void PlayerCombat::CastHealNow(int amount)
{
    mBody->Heal(std::min(amount, mBody->GetMaxHp() - mBody->GetHp()));
    const auto response = React("onHeal", {amount});
    if (response.proceed && (Effects(response).effect.empty() || Effects(response).effect == "Heal"))
        mHealEffect = std::make_unique<HealEffect>(mApp, mBody->GetPosition());
}

//-----------------------------------------------------------------------------
void PlayerCombat::ShootFireBall(float speed, int damage)
{
    const Vector3 position = mBody->GetPosition() + mBody->GetForward() * kFireForwardOffset
                           + Vector3(0.0f, kFireHeight, 0.0f);

    // 撃つ前にロックが外れた・切り替わった場合は正面へ直進する。
    const auto* target = mBody->GetLockedTarget();
    if (!mCastTargetId || toy::kit::Prefab::TargetId(target) != mCastTargetId) target = nullptr;
    Vector3 direction = target ? target->GetCenterPosition() - position : mBody->GetForward();
    if (direction.LengthSq() < Math::NearZeroEpsilon) direction = mBody->GetForward();
    direction.Normalize();

    mFireBalls.push_back(std::make_unique<FireBall>(mApp, position, direction, target, *mBody, speed, damage));
}

} // namespace onitaiji
