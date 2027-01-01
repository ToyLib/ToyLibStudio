#include "../ActionFactories.h"
#include "../Targeting/ActionTarget.h"
#include "KitCharacter/Actions/Combat/AttackAction.h"
#include "KitCharacter/Combat/AttackPath.h"
#include "KitCore/Application/Audio.h"
#include "KitGameplay/MovementUtil.h"
#include "KitGameplay/Projectile/ProjectileShots.h"

namespace toy::kit
{
namespace
{
Vector3 AimPoint(const Prefab& target)
{
    const auto* character = dynamic_cast<const Character*>(&target);
    const auto center = target.GetBodyCollider()->GetCenterPosition();
    if (!character || character->Hurtboxes().empty())
    {
        return center;
    }
    const auto parts = character->Hurtboxes();
    const auto part = std::ranges::min_element(parts, {}, [center](const auto* box)
    {
        return (box->GetCenterPosition() - center).LengthSq();
    });
    return (*part)->GetCenterPosition();
}
}

bool ClearProjectilePath(Application& app, const Character& body, const Prefab& target, float height)
{
    return target.GetBodyCollider() && target.GetBodyCollider()->GetEnabled() &&
           ClearAttackPath(app, body, body.GetPosition() + Vector3(0, height, 0), AimPoint(target));
}

namespace runtime
{
namespace
{
// 弾は攻撃モーションが終わった後も射手ごとに更新する。
struct ProjectileState
{
    Application* app{};
    ProjectileAttackDesc settings{};
    SkillProjectile projectile{};
    ProjectileShots<> shots{};
    std::shared_ptr<Cooldown> cooldown{};
    std::function<void()> onStarted{};
};

bool CanAim(const Character& body, const Prefab* target, const ProjectileAttackDesc& settings)
{
    return ValidActionTarget(target) && target->GetBodyCollider() && target->GetBodyCollider()->GetEnabled() &&
           !body.IsDefeated() && (!settings.airborne || (body.Gravity() && body.Gravity()->AtAltitude()));
}

class ProjectileAttackAction final : public ActionInstance
{
public:
    ProjectileAttackAction(AttackSpec attack, std::shared_ptr<ProjectileState> state)
        : mAttack(attack), mState(std::move(state)) {}

    bool TryStart(Character& body, const ActionRequest& request) override
    {
        if (!CanAim(body, request.target, mState->settings) || !mState->cooldown->IsReady() ||
            !mAttack.TryStart(body, request))
        {
            return false;
        }
        mTarget = request.target->GetTargetHandle();
        mCooldownSec = mState->settings.cooldownSec.value_or(request.State().combat.attackCooldownSec);
        if (mState->onStarted)
        {
            mState->onStarted();
        }
        return true;
    }

    ActionStatus Update(Character& body, float dt) override
    {
        const auto* target = mTarget.Resolve();
        const auto& settings = mState->settings;
        if (!CanAim(body, target, settings) ||
            (!mCount && GetDistanceXZ(body, target->GetPosition()) < settings.minDistance))
        {
            return ActionStatus::Cancelled;
        }
        const float progress = body.MotionPlayer()->GetNormalizedTime();
        while (mCount < settings.count && progress >= settings.firstShot + settings.interval * mCount)
        {
            const auto origin = body.GetPosition() + Vector3(0, settings.height, 0);
            // 固定照準でも各弾の発射直前に遮蔽を再確認する。
            const auto aim = settings.lockDirection && mCount ? origin + mShotVector : AimPoint(*target);
            auto direction = aim - origin;
            if (direction.LengthSq() < Math::NearZeroEpsilon || !ClearAttackPath(*mState->app, body, origin, aim))
            {
                return ActionStatus::Cancelled;
            }
            if (!mCount)
            {
                mShotVector = direction;
            }
            direction.Normalize();
            const auto& [asset, particles] = mState->projectile;
            const auto info = ProjectileShot::MakeCreateInfo(particles, asset.desc, body, {});
            mState->shots.Spawn({}, mState->app, origin, direction, nullptr, body, asset, info);
            if (!settings.sound.path.empty())
            {
                const auto [mount, path] = mState->app->GetAssetManager()->SplitPath(settings.sound.path);
                PlaySE3D(mState->app, mount, path, origin, {.volume = settings.sound.volume});
            }
            ++mCount;
        }
        return mAttack.Update(body, dt);
    }

    std::string Finish(Character& body, const ActionRun& run) noexcept override
    {
        mState->cooldown->Start(mCooldownSec);
        return mAttack.Finish(body, run);
    }

private:
    AttackAction mAttack;
    std::shared_ptr<ProjectileState> mState{};
    TargetHandle mTarget{};
    Vector3 mShotVector{};
    float mCooldownSec{};
    int mCount{};
};
}

void RegisterProjectileAttack(CharacterRegistry& registry, const ProjectileAttackDesc& settings)
{
    ActionSpec spec{settings.id, "攻撃モーションに合わせて対象へ投射物を発射する", {}};
    spec.policy = {{"Movement", "UpperBody"}, 1, false, false, true, settings.duration};
    spec.catalogOngoing = true;
    spec.preset = "ProjectileAttack";
    spec.source = ActionSource::Character;
    registry.RegisterAction(std::move(spec));
    registry.binders.emplace_back([settings](CharacterRegistry& bindings, Application* app,
                                              Character& shooter, const CharacterDesc& data)
    {
        auto state = std::make_shared<ProjectileState>();
        state->app = app;
        state->settings = settings;
        state->projectile = std::move(bindings.skillProjectiles.value().at(settings.projectile));
        state->cooldown = bindings.projectileCooldown ? bindings.projectileCooldown : std::make_shared<Cooldown>();
        bindings.projectileCooldown = state->cooldown;
        state->onStarted = bindings.onProjectileAttackStarted;
        shooter.OnDamaged().Connect([weak = std::weak_ptr(state), &shooter](const auto&)
        {
            if (auto active = weak.lock(); active && shooter.IsDefeated())
            {
                active->shots.Deactivate();
            }
        });
        shooter.OnDespawnStarted().Connect([weak = std::weak_ptr(state)](const auto&)
        {
            if (auto active = weak.lock())
            {
                active->shots.Deactivate();
            }
        });
        AttackTiming timing{settings.firstShot, 1.f};
        timing.useHitbox = false;
        const auto clips = data.ResolveMotions();
        const AttackSpec attack{clips.projectileAttack, settings.airborne ? clips.hover : data.ResolveMotions().idle,
                                timing, false, AnimFlags::None, true, false};
        auto& action = bindings.actions.at(settings.id);
        action.canStart = [state, check = action.canStart](const Character& body, const ActionRequest& request)
        {
            return state->cooldown->IsReady() && CanAim(body, request.target, state->settings) &&
                   (!check || check(body, request)) &&
                   ClearProjectilePath(*state->app, body, *request.target, state->settings.height);
        };
        action.create = [attack, state]
        {
            return std::make_unique<ProjectileAttackAction>(attack, state);
        };
        return CharacterRegistry::Resident{state, [state, &shooter](float dt)
        {
            if (shooter.IsDefeated())
            {
                state->shots.Deactivate();
                return;
            }
            state->cooldown->Update(dt);
            state->shots.Update(dt, nullptr);
        }};
    });
}
}
}
