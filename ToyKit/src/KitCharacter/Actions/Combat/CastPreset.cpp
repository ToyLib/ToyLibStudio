#include "../ActionFactories.h"
#include "KitCharacter/Actions/Combat/CastPreset.h"
#include "KitCharacter/Actions/Combat/AttackAction.h"
#include "KitCharacter/Combat/AttackPath.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {
namespace {

struct CastState
{
    Application* app{};
    CastDesc settings;
    CastEffect effect;
    ProjectileAsset asset;
    ProjectileParticles particles;
    ProjectileShots<> shots;
    int charge{}, release{}, idle{};
};

void FireStraight(const CastWave& wave)
{
    auto direction = wave.aim - wave.origin;
    if (direction.LengthSq() < Math::NearZeroEpsilon ||
        !ClearAttackPath(*wave.app, wave.body, wave.origin, wave.aim))
    {
        return;
    }
    direction.Normalize();
    const auto info = ProjectileShot::MakeCreateInfo(wave.particles, wave.asset.desc, wave.body, {});
    wave.shots.Spawn({}, wave.app, wave.origin, direction, nullptr, wave.body, wave.asset, info);
}

class CastPreset final : public ActionInstance
{
public:
    explicit CastPreset(std::shared_ptr<CastState> state) : mState(std::move(state))
    {
        const auto& cast = mState->settings;
        mProgress.waves = cast.waves;
        if (const auto* motion = std::get_if<CastMotion>(&cast.timing))
        {
            AttackTiming timing{motion->hitStart, motion->hitEnd};
            timing.useHitbox = motion->useHitbox;
            mAttack.emplace(AttackSpec{mState->release, mState->idle, timing, false, AnimFlags::None, true, false});
            mProgress.normalized = true;
            mFirst = motion->firstShot;
        }
        else
        {
            mFirst = std::get<CastSeconds>(cast.timing).windup;
        }
        mProgress.next = mFirst;
    }

    bool TryStart(Character& body, const ActionRequest& request) override
    {
        const auto* target = request.target;
        if (!target || target->IsDefeated() || !target->GetBodyCollider() ||
            (mAttack ? !target->IsActive() : (!body.IsMovable() || body.IsDefeated())))
        {
            return false;
        }
        // 開始時だけ対象を参照する。発射時には照準点だけを使う。
        mProgress.aim = target->GetBodyCollider()->GetCenterPosition();
        mProgress.origin = Origin(body);
        if (!ClearAttackPath(*mState->app, body, mProgress.origin, mProgress.aim))
        {
            return false;
        }
        if (mAttack)
        {
            if (!mAttack->TryStart(body, request))
            {
                return false;
            }
        }
        else
        {
            FaceTowardPointXZ(body, mProgress.aim);
            body.CrossFadeAnimation(mState->charge, std::get<CastSeconds>(mState->settings.timing).blend);
        }
        if (mState->effect.warning)
        {
            mState->effect.warning(mState->app, body, true);
        }
        return true;
    }

    ActionStatus Update(Character& body, float dt) override
    {
        if (mAttack)
        {
            if (body.IsAttacking() && !body.IsDefeated())
            {
                // 攻撃の終了通知より先に再生位置が待機の先頭へ戻る場合がある。
                mProgress.time = std::max(mProgress.time, body.MotionPlayer()->GetNormalizedTime());
                Emit(body);
            }
            return mAttack->Update(body, dt);
        }
        if (body.IsDefeated() || !body.IsActive())
        {
            return ActionStatus::Cancelled;
        }
        mProgress.time += dt;
        Emit(body);
        const auto& cast = mState->settings;
        const float end = mFirst + (cast.interval * (cast.waves - 1) + std::get<CastSeconds>(cast.timing).recovery);
        return mProgress.time >= end ? ActionStatus::Completed : ActionStatus::Running;
    }

    std::string Finish(Character& body, const ActionRun& run) noexcept override
    {
        if (mState->effect.warning)
        {
            mState->effect.warning(mState->app, body, false);
        }
        return mAttack ? mAttack->Finish(body, run) : std::string{};
    }

    CastProgress Progress() const
    {
        auto result = mProgress;
        if (const auto* motion = std::get_if<CastMotion>(&mState->settings.timing); motion && motion->useHitbox)
        {
            if (result.time >= motion->hitStart && result.time < motion->hitEnd)
            {
                result.phase = CastPhase::Firing;
                return result;
            }
            if (result.time < motion->hitStart && !result.emitted)
            {
                return result;
            }
        }
        if (result.emitted == result.waves)
        {
            result.phase = CastPhase::Recovery;
        }
        else if (result.emitted)
        {
            result.phase = CastPhase::Firing;
        }
        return result;
    }

private:
    Vector3 Origin(const Character& body) const
    {
        return body.GetPosition() + Vector3(0, mState->settings.originHeight, 0);
    }

    void Emit(Character& body)
    {
        auto& p = mProgress;
        while (p.emitted < p.waves && p.time >= p.next && !body.IsDefeated())
        {
            if (!mAttack && !p.emitted)
            {
                body.PlayAnimationOnce(mState->release, mState->idle);
            }
            p.origin = Origin(body);
            const int index = p.emitted++;
            p.next = mFirst + mState->settings.interval * p.emitted;
            mState->effect.fire({mState->app, body, p.origin, p.aim, index, mState->shots,
                                 mState->asset, mState->particles});
        }
    }

    std::shared_ptr<CastState> mState;
    std::optional<AttackAction> mAttack;
    CastProgress mProgress;
    float mFirst{};
};
}

std::optional<CastProgress> InspectCast(const ActionInstance& instance)
{
    if (const auto* cast = dynamic_cast<const CastPreset*>(&instance))
    {
        return cast->Progress();
    }
    return {};
}

void RegisterCast(CharacterRegistry& registry, const CharacterDesc& data, const CastDesc& cast)
{
    CastEffect effect;
    if (cast.effect == "ToyKit.Projectile")
    {
        effect.description = "詠唱開始時に狙った地点へ直進弾を放つ";
        effect.projectile = cast.projectile;
        effect.fire = FireStraight;
    }
    else if (const auto it = registry.castEffects.find(cast.effect); it != registry.castEffects.end())
    {
        effect = it->second;
    }
    const bool available = !effect.description.empty() && (!cast.waves || effect.fire) &&
                           (!effect.accepts || effect.accepts(data, cast));
    ActionSpec spec{cast.id, available ? effect.description : "使用できない Cast effect: " + cast.effect, {}};
    spec.policy = {{"Movement", "UpperBody"}, 1, false, false, cast.cancelOnDamage};
    spec.catalogOngoing = true;
    spec.catalogOnly = !available;
    spec.preset = "Cast";
    spec.source = ActionSource::Character;
    registry.RegisterAction(std::move(spec));
    if (!available)
    {
        return;
    }
    registry.binders.emplace_back([cast, effect](CharacterRegistry& bindings, Application* app,
                                                 Character& body, const CharacterDesc& character)
    {
        auto state = std::make_shared<CastState>();
        state->app = app;
        state->settings = cast;
        state->effect = effect;
        state->idle = character.ResolveMotions().idle;
        const auto clips = character::ResolveMotionClips(character);
        if (const auto* sec = std::get_if<CastSeconds>(&cast.timing))
        {
            state->charge = clips.at(sec->charge);
            state->release = clips.at(sec->release);
        }
        else
        {
            state->release = clips.at(std::get<CastMotion>(cast.timing).motion);
        }
        if (!effect.projectile.empty())
        {
            auto& projectile = bindings.castProjectiles.at(cast.id);
            state->asset = std::move(projectile.asset);
            // 作品の既存技では飛行中の粒子だけを使う。
            if (cast.effect == "ToyKit.Projectile")
            {
                state->particles = std::move(projectile.particles);
            }
            else
            {
                state->particles.flight = std::move(projectile.particles.flight);
            }
        }
        bindings.actions.at(cast.id).create = [state]
        {
            return std::make_unique<CastPreset>(state);
        };
        body.OnDespawnStarted().Connect([weak = std::weak_ptr(state)](const auto&)
        {
            if (auto active = weak.lock())
            {
                active->shots.Deactivate();
            }
        });
        return CharacterRegistry::Resident{state, [state, &body](float dt)
        {
            if (body.IsDefeated())
            {
                state->shots.Deactivate();
                return;
            }
            state->shots.Update(dt, nullptr);
        }};
    });
}
} // namespace toy::kit::runtime
