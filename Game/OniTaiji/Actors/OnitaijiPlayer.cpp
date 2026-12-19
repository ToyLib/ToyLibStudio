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
namespace rt = toy::kit::runtime;
using toy::kit::Character;
using toy::Button;

class FieldBehavior : public rt::Behavior
{
    void Input(rt::BehaviorContext& ctx, const toy::InputState& input) override
    {
        ctx.Request("ToyKit.Move", &input);
        if (input.Pressed(Button::A)) ctx.Request("ToyKit.Jump");
        if (input.Pressed(Button::L1) || input.Pressed(Button::R1)) ctx.Request("OniTaiji.SelectTarget", &input);
        if (!input.Down(Button::L2))
        {
            if (input.Pressed(Button::B)) ctx.Request("OniTaiji.Release");
            return;
        }
        if (input.Pressed(Button::X)) ctx.Request("OniTaiji.Heal");
        else if (input.Pressed(Button::B)) ctx.Request("OniTaiji.Slash");
        else if (input.Pressed(Button::Y)) ctx.Request("OniTaiji.Fire");
    }
};

// Same bindings in both modes. Character selects orbit movement while locked.
class BattleBehavior final : public FieldBehavior {};

class Technique final : public rt::ActionInstance
{
    std::shared_ptr<PlayerCombat> combat;
    PlayerAction action;
public:
    Technique(std::shared_ptr<PlayerCombat> service, PlayerAction skill)
        : combat(std::move(service)), action(skill) {}
    bool TryStart(Character&, const rt::ActionRequest&) override
    {
        return combat && combat->Attack(action);
    }
    rt::ActionStatus Update(Character& body, float) override
    {
        return body.IsAttacking() ? rt::ActionStatus::Running : rt::ActionStatus::Completed;
    }
    std::string Finish(Character&, const rt::ActionRun& run) noexcept override
    {
        if (run.status != rt::ActionStatus::Completed) combat->Interrupt();
        return {};
    }
};

constexpr std::pair<const char*, PlayerAction> skills[] = {
    {"OniTaiji.Slash", PlayerAction::Slash}, {"OniTaiji.Heal", PlayerAction::Heal}, {"OniTaiji.Fire", PlayerAction::Fire}
};

const bool published = [] {
    PlayerAPI().Publish("OniTaiji");
    rt::CharacterRegistry::Publish("OniTaiji", [](auto& registry, const auto& assets) {
        RegisterPlayer(registry, assets);
    });
    return true;
}();
}

void RegisterPlayer(rt::CharacterRegistry& registry, const std::filesystem::path& assets,
                    std::weak_ptr<PlayerCombat>* observer)
{
    rt::ActionSpec select{"OniTaiji.SelectTarget", "L1 / R1 で対象切替",
        [](Character& body, const rt::ActionRequest& r) {
            toy::kit::character::SelectPlayerTarget(body, *r.input);
            return true;
        }, true, true};
    select.allowWhileBusy = true;
    registry.RegisterAction(std::move(select));
    rt::ActionSpec release{"OniTaiji.Release", "ロック解除", [](Character& body, const auto&) {
        body.ReleaseTarget();
        return true;
    }, true};
    release.allowWhileBusy = release.allowDuringHitStop = true;
    registry.RegisterAction(std::move(release));
    std::vector<std::string> required{"ToyKit.Move", "ToyKit.Jump", "OniTaiji.SelectTarget", "OniTaiji.Release"};
    for (const auto& [name, skill] : skills)
    {
        required.emplace_back(name);
        rt::ActionSpec spec{name, skill == PlayerAction::Slash ? "剣攻撃" :
                                  skill == PlayerAction::Fire ? "火球" : "回復", {}, true};
        spec.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
        spec.create = [skill] { return std::make_unique<Technique>(nullptr, skill); };
        registry.RegisterAction(std::move(spec));
    }
    registry.behaviors.emplace("OniTaiji.Field", rt::CharacterRegistry::BehaviorSpec{required,
        [](const auto&) { return std::make_unique<FieldBehavior>(); }});
    registry.behaviors.emplace("OniTaiji.Battle", rt::CharacterRegistry::BehaviorSpec{required,
        [](const auto&) { return std::make_unique<BattleBehavior>(); }});
    // Keep the first attack owned by Field until its animation finishes.
    registry.conditions.emplace("OniTaiji.TargetLocked", [](const rt::Observation& o) {
        return o.body.IsTargetLocked() && !o.body.IsAttacking();
    });
    registry.conditions.emplace("OniTaiji.TargetReleased", [](const rt::Observation& o) {
        return !o.body.IsTargetLocked() && !o.body.IsAttacking();
    });
    registry.bind = [assets, observer](rt::CharacterRegistry& bound, toy::Application* app, Character& body,
                                     const toy::kit::character::CharacterData& data) -> rt::CharacterRegistry::Resident {
        if (data.role != toy::kit::character::CharacterRole::Player) return {};
        auto combat = std::make_shared<PlayerCombat>(app, data.player.motions, assets);
        combat->Start(body);
        if (observer) *observer = combat;
        for (const auto& [name, skill] : skills)
            bound.actions.at(name).create = [combat, skill] { return std::make_unique<Technique>(combat, skill); };
        return [combat](float dt) { combat->Update(dt); };
    };
}

PlayerCombat::PlayerCombat(toy::Application* app, const toy::kit::character::PlayerMotions& motions,
                           const std::filesystem::path& assets)
    : mMotions(motions), mApp(app),
      mScript(assets / "Scripts/Player.lua", PlayerAPI()) {}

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
    body.SetAnimationSpeed(mAnimationSpeed);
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
    if (!mBody->IsDefeated() && !mBody->IsHitStopping()) mBody->SetAnimationSpeed(mAnimationSpeed);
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
bool PlayerCombat::Attack(PlayerAction action)
{
    if (action == PlayerAction::None || !Body() || !mBody->IsMovable()) return false;
    if (action != PlayerAction::Heal && !mBody->TryLockOnTarget()) return false;
    auto mp = mMp;
    auto cooldown = mMagicCooldown;
    const auto plan = PrepareAttack(action, mScript, mBody->GetHp(), mBody->GetMaxHp(), mp, cooldown);
    if (!plan) return false;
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
    if (!mBody->PlayAttack(clip, mMotions.idle, plan->timing,
                           plan->trail ? toy::AnimFlags::Trail : toy::AnimFlags::None)) return false;
    mMp = mp;
    mMagicCooldown = cooldown;
    mSpells.Begin(spell, clip, plan->heal);
    if (spell == Spell::Heal) React("onHealCast", {}, {"Cast", 0.5f});
    else if (spell == Spell::Fire) React("onFireCast", {}, {"FireCast", 0.5f});
    else React("onSlash", {}, {"Shake", 0.5f});
    return true;
}

void PlayerCombat::Interrupt() noexcept
{
    mSpells.Cancel();
    if (!Body() || !mBody->IsAttacking()) return;
    mBody->CancelAttack();
    if (mBody->IsDefeated()) return;
    mBody->SetMovable(true);
    mBody->PlayAnimation(mMotions.idle);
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
