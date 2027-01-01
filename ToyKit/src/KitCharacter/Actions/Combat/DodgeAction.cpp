#include "../ActionFactories.h"
#include "KitCharacter/Actions/Combat/DodgeAction.h"
#include "../Targeting/ActionTarget.h"
#include "../Navigation/GroundPath.h"
#include "KitCharacter/Definition/CharacterFile.h"

namespace toy::kit::runtime {

// 方向と軌道は開始時に固定する。入力・対象への参照は保持しない。
class DodgeAction final : public ActionInstance
{
public:
    DodgeAction(const DodgeDesc& settings, CharacterRole role, ResolvedMotions clips, int custom)
        : mSettings(settings), mRole(role), mClips(clips), mClip(custom) {}

    bool TryStart(Character& body, const ActionRequest& request) override
    {
        if (!request.dodge || !mSettings.ValidTimingAndDistance() || body.IsDodging() || !body.mDodgeCooldown.IsReady() ||
            !body.IsMovable() || !body.IsGrounded() || !body.GetBodyCollider() ||
            body.IsAttacking() || body.IsPlayingAnimationOnce())
        {
            return false;
        }
        auto [x, z, fallback] = *request.dodge;
        if (fallback != 0 && std::abs(fallback) != 1)
        {
            return false;
        }
        const double length = std::hypot(double(x), double(z));
        if (!(length > 0) || !std::isfinite(length))
        {
            return false;
        }
        auto forward = body.GetForward();
        if (mRole == CharacterRole::Player)
        {
            if (const auto* target = body.GetLockedTarget())
            {
                forward = target->GetOwner()->GetPosition() - body.GetPosition();
            }
        }
        else if (ValidActionTarget(request.target))
        {
            forward = request.target->GetPosition() - body.GetPosition();
        }
        forward.y = 0;
        if (forward.LengthSq() < .000001f)
        {
            forward = body.GetForward();
            forward.y = 0;
        }
        if (forward.LengthSq() < .000001f)
        {
            return false;
        }
        forward.Normalize();
        mDirection = forward * float(z / length) + Vector3(forward.z, 0, -forward.x) * float(x / length);
        const float step = std::min(kStep, mSettings.distance);
        if (!Clear(body, step))
        {
            if (!fallback)
            {
                return false;
            }
            x = fallback;
            z = 0;
            mDirection = Vector3(forward.z, 0, -forward.x) * x;
            if (!Clear(body, step))
            {
                return false;
            }
        }
        if (mClip < 0 && mSettings.motion.empty())
        {
            mClip = DefaultClip(body, x, z);
        }
        if (mClip < 0)
        {
            return false;
        }
        mOrigin = body.GetPosition();
        body.BeginDodge(this);
        UpdateProtection(body);
        body.PlayAnimation(mClip);
        return true;
    }

    ActionStatus Update(Character& body, float dt) override
    {
        if (!body.IsMovable())
        {
            return ActionStatus::Cancelled;
        }
        const double elapsed = mElapsed + dt;
        if (!mBlocked && mElapsed < mSettings.duration)
        {
            const double duration = mSettings.duration;
            const double goal = mSettings.distance * (std::min(elapsed, duration) / duration);
            while (mMoved < goal)
            {
                const float distance = float(std::min(double(kStep), goal - mMoved));
                const auto before = body.GetPosition();
                if (!Clear(body, distance) || !body.MoveUntilWall(mDirection * distance) ||
                    GetDistanceXZ(body, before) + .0001f < distance)
                {
                    mBlocked = true;
                    mStopTime = std::max(mElapsed, duration * mMoved / mSettings.distance);
                    break;
                }
                mMoved = std::min(goal, mMoved + kStep);
            }
        }
        mElapsed = elapsed;
        UpdateProtection(body);
        const double stop = mBlocked ? mStopTime : mSettings.duration;
        if (mElapsed + 1.e-7 < stop + mSettings.recovery)
        {
            return ActionStatus::Running;
        }
        return mBlocked ? ActionStatus::Failed : ActionStatus::Completed;
    }

    DodgeProgress Progress() const
    {
        return {mOrigin, mOrigin + mDirection * mSettings.distance,
                mBlocked || mElapsed >= mSettings.duration, Protected()};
    }

    const char* EndReason() const noexcept override { return mBlocked ? "blocked" : "dodged"; }

    std::string Finish(Character& body, const ActionRun&) noexcept override
    {
        if (body.mDodgeOwner != this)
        {
            return {};
        }
        body.EndDodge(mSettings.cooldown);
        const auto* player = body.MotionPlayer();
        if (body.IsActive() && body.IsMovable() && player && player->IsLooping() && player->CurrentClip() == mClip)
        {
            body.PlayAnimation(mRole == CharacterRole::Player ? mClips.GroundClip(false, body.IsTargetLocked()) : mClips.idle);
        }
        return {};
    }

private:
    static constexpr float kStep{.1f};

    bool Clear(const Character& body, float distance) const
    {
        // 同一フレームの分割移動でも、足元と胴体の判定を直前の位置に同期する。
        body.GetWorldTransform();
        const auto from = GroundPath::Position(body);
        auto next = from + mDirection * distance;
        return body.IsGrounded() && GroundPath(body).Trace(from, next);
    }

    int DefaultClip(const Character& body, float x, float z) const
    {
        if (mRole == CharacterRole::Player)
        {
            return mClips.GroundClip(true, body.IsTargetLocked());
        }
        if (mRole == CharacterRole::NPC)
        {
            return mClips.wander;
        }
        if (std::abs(x) > std::abs(z))
        {
            return mClips.strafe;
        }
        return z < 0 ? mClips.retreat : mClips.chase;
    }

    void UpdateProtection(Character& body) const
    {
        body.mDodgeProtected = Protected();
    }

    bool Protected() const
    {
        const auto& window = mSettings.invulnerable;
        const float elapsed = static_cast<float>(mElapsed);
        return !mBlocked && window && elapsed >= window->start && elapsed < window->end;
    }

    DodgeDesc mSettings;
    CharacterRole mRole{};
    ResolvedMotions mClips;
    int mClip{};
    Vector3 mOrigin{}, mDirection{};
    double mElapsed{}, mMoved{}, mStopTime{};
    bool mBlocked{};
};

std::optional<DodgeProgress> InspectDodge(const ActionInstance& instance)
{
    if (const auto* dodge = dynamic_cast<const DodgeAction*>(&instance))
    {
        return dodge->Progress();
    }
    return std::nullopt;
}

ActionSpec MakeDodgeAction(const CharacterDesc& data, const DodgeDesc& settings)
{
    ActionSpec spec{settings.id, "向きを保って指定方向に地上回避する", {}};
    spec.argument = ActionArgument::Dodge;
    spec.preset = "Dodge";
    spec.source = ActionSource::Character;
    spec.policy = {{"Movement", "UpperBody"}, 1, false, false, true, settings.duration + settings.recovery};
    int clip = -1;
    if (!settings.motion.empty())
    {
        const auto clips = character::ResolveMotionClips(data);
        if (const auto it = clips.find(settings.motion); it != clips.end())
        {
            clip = it->second;
        }
    }
    spec.create = [settings, role = data.role, clips = data.ResolveMotions(), clip]
    {
        return std::make_unique<DodgeAction>(settings, role, clips, clip);
    };
    return spec;
}

} // namespace toy::kit::runtime
