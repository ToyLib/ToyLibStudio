#include "../ActionFactories.h"
#include "../Targeting/ActionTarget.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "Physics/ColliderComponent.h"
#include "Engine/Core/Actor.h"

namespace toy::kit::runtime {

class GuardAction final : public ActionInstance
{
public:
    GuardAction(const GuardDesc& settings, int clip, int idle, int battleIdle, bool player)
        : mSettings(settings), mClip(clip), mIdle(idle), mBattleIdle(battleIdle), mPlayer(player) {}

    bool TryStart(Character& body, const ActionRequest& request) override
    {
        mDuration = request.guard.duration;
        if (!mSettings.ValidSettings() || mClip < 0 || !body.IsGrounded() || !body.IsMovable() ||
            body.IsGuarding() || body.IsDodging() || body.IsAttacking() || body.IsPlayingAnimationOnce() ||
            (mDuration && (!std::isfinite(*mDuration) || *mDuration <= mSettings.startup)))
        {
            return false;
        }
        auto forward = body.GetForward();
        if (mPlayer)
        {
            if (const auto* lock = body.GetLockedTarget())
            {
                forward = lock->GetOwner()->GetPosition() - body.GetPosition();
            }
        }
        else if (ValidActionTarget(request.target))
        {
            forward = request.target->GetPosition() - body.GetPosition();
        }
        forward.y = 0;
        if (forward.LengthSq() < Math::NearZeroEpsilon)
        {
            forward = body.GetForward();
            forward.y = 0;
        }
        if (forward.LengthSq() < Math::NearZeroEpsilon)
        {
            return false;
        }
        forward.Normalize();
        mState = std::make_shared<GuardProgress>();
        if (ValidActionTarget(request.target))
        {
            mState->targetId = request.target->GetTargetHandle().InstanceId();
        }
        mState->forward = forward;
        mState->angleDeg = mSettings.angleDeg;
        mState->reduction = mSettings.reduction;
        mState->ready = mSettings.startup == 0.f;
        body.mGuard = mState;
        body.StopMovementInput();
        body.SetRotation(Quaternion(Vector3::UnitY, std::atan2(forward.x, forward.z)));
        body.PlayAnimation(mClip);
        return true;
    }

    ActionStatus Update(Character& body, float dt) override
    {
        if (!body.IsGrounded())
        {
            mAirborne = true;
            return ActionStatus::Failed;
        }
        mElapsed += dt;
        const auto elapsed = static_cast<float>(mElapsed);
        if (mDuration && elapsed >= *mDuration)
        {
            return ActionStatus::Completed;
        }
        mState->ready = elapsed >= mSettings.startup;
        return ActionStatus::Running;
    }

    std::uint64_t GuardedTarget() const noexcept override
    {
        return mState && mState->blockedTarget ? mState->targetId : 0;
    }

    const char* EndReason() const noexcept override { return mAirborne ? "airborne" : "expired"; }

    std::string Finish(Character& body, const ActionRun&) noexcept override
    {
        if (!mState || body.mGuard.lock() != mState)
        {
            return {};
        }
        body.mGuard.reset();
        body.RestoreMovementInput();
        const auto* player = body.MotionPlayer();
        if (!mAirborne && body.IsActive() && body.IsMovable() && player &&
            player->IsLooping() && player->CurrentClip() == mClip)
        {
            body.PlayAnimation(mPlayer && body.IsTargetLocked() ? mBattleIdle : mIdle);
        }
        return {};
    }

private:
    GuardDesc mSettings;
    int mClip{}, mIdle{}, mBattleIdle{};
    bool mPlayer{}, mAirborne{};
    double mElapsed{};
    std::optional<float> mDuration{};
    std::shared_ptr<GuardProgress> mState;
};

ActionSpec MakeGuardAction(const CharacterDesc& data, const GuardDesc& settings)
{
    ActionSpec spec{settings.id, "正面の攻撃を防ぐ", {}};
    spec.argument = ActionArgument::Guard;
    spec.preset = "Guard";
    spec.source = ActionSource::Character;
    spec.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
    const auto clips = data.ResolveMotions();
    const bool player = data.role == CharacterRole::Player;
    int clip = player ? clips.battleIdle : clips.idle;
    if (settings.motion.empty())
    {
        if (const auto it = data.motions.custom.find("guard"); it != data.motions.custom.end())
        {
            clip = it->second;
        }
    }
    else
    {
        const auto motions = character::ResolveMotionClips(data);
        const auto it = motions.find(settings.motion);
        clip = it == motions.end() ? -1 : it->second;
    }
    spec.create = [settings, clip, idle = clips.idle, battleIdle = clips.battleIdle, player]
    {
        return std::make_unique<GuardAction>(settings, clip, idle, battleIdle, player);
    };
    return spec;
}

} // namespace toy::kit::runtime
