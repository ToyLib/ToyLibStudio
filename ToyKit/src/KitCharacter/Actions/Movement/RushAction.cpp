#include "../ActionFactories.h"
#include "../Targeting/ActionTarget.h"
#include "KitCharacter/Combat/AttackPath.h"
#include "KitCore/Application/Audio.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime
{
namespace
{
class RushAction final : public ActionInstance
{
public:
    RushAction(const RushDesc& settings, int clip, std::shared_ptr<Cooldown> cooldown)
        : mSettings(settings), mClip(clip), mCooldown(std::move(cooldown)) {}

    bool TryStart(Character& body, const ActionRequest& request) override
    {
        if (!ValidActionTarget(request.target) || !mCooldown->IsReady())
        {
            return false;
        }
        mTarget = request.target->GetTargetHandle();
        const auto goal = request.target->GetPosition();
        mDirection = DirectionTowardPointXZ(body, goal);
        mDistance = GetDistanceXZ(body, goal) - mSettings.stopDistance;
        mRemaining = mSettings.duration;
        FaceTowardPointXZ(body, goal);
        body.PlayAnimation(mClip);
        if (auto* actor = body.GetActorHandle().Resolve(); actor && !mSettings.sound.path.empty())
        {
            const auto [mount, path] = actor->GetApp()->GetAssetManager()->SplitPath(mSettings.sound.path);
            PlaySE3D(actor->GetApp(), mount, path, body.GetPosition(),
                     {.volume = mSettings.sound.volume});
        }
        mCooldown->Start(mSettings.cooldownSec);
        body.SetAttackColliderActive(true, mSettings.knockback);
        mHit = body.OnAttackHit().Subscribe([this, &body](const auto&)
        {
            // 次の更新を待たず、最初の命中で判定を閉じる。
            mLanded = true;
            body.SetAttackColliderActive(false);
        });
        return true;
    }

    ActionStatus Update(Character& body, float dt) override
    {
        if (mLanded || mRemaining <= 0)
        {
            return ActionStatus::Completed;
        }
        const auto* target = mTarget.Resolve();
        if (!ValidActionTarget(target))
        {
            return ActionStatus::Cancelled;
        }
        const float elapsed = std::min(dt, mRemaining);
        mRemaining -= elapsed;
        if (mSettings.tracking)
        {
            const auto goal = target->GetPosition();
            if (GetDistanceXZ(body, goal) <= mSettings.stopDistance)
            {
                return ActionStatus::Completed;
            }
            FaceTowardPointXZ(body, goal);
            MoveTowardPointXZ(body, goal, mSettings.speed, elapsed, mSettings.stopDistance);
        }
        else
        {
            const float step = std::min(mDistance, mSettings.speed * elapsed);
            mDistance -= step;
            if (step <= 0 || !body.WalkToward(body.GetPosition() + mDirection * step, mSettings.speed, elapsed))
            {
                body.SetAttackColliderActive(false);
                return ActionStatus::Completed;
            }
        }
        return ActionStatus::Running;
    }

    std::string Finish(Character& body, const ActionRun&) noexcept override
    {
        mHit.reset();
        body.SetAttackColliderActive(false);
        return {};
    }

private:
    RushDesc mSettings{};
    int mClip{};
    std::shared_ptr<Cooldown> mCooldown{};
    TargetHandle mTarget{};
    Vector3 mDirection{};
    float mDistance{};
    float mRemaining{};
    std::shared_ptr<void> mHit{};
    bool mLanded{};
};
}

void RegisterRush(CharacterRegistry& registry, const RushDesc& settings, int clip)
{
    ActionSpec spec{settings.id, "対象に突進し、最初の命中で攻撃判定を閉じる", {}};
    spec.policy = {{"Movement", "UpperBody"}, 1, false, false, true, settings.duration};
    spec.catalogOngoing = true;
    spec.preset = "Rush";
    spec.source = ActionSource::Character;
    registry.RegisterAction(std::move(spec));
    registry.binders.emplace_back([settings, clip](auto& bindings, Application* app, auto&, const auto&)
    {
        auto cooldown = std::make_shared<Cooldown>();
        auto& action = bindings.actions.at(settings.id);
        action.canStart = [settings, app, cooldown](const Character& body, const ActionRequest& request)
        {
            if (cooldown->IsActive() || !body.IsMovable() || !ValidActionTarget(request.target))
            {
                return false;
            }
            const auto goal = request.target->GetPosition();
            const float distance = GetDistanceXZ(body, goal);
            const Vector3 height(0, 1, 0);
            return distance >= settings.minDistance && (!settings.maxDistance || distance <= settings.maxDistance) &&
                   (!settings.requireClearPath || ClearAttackPath(*app, body, body.GetPosition() + height, goal + height));
        };
        action.create = [settings, clip, cooldown]
        {
            return std::make_unique<RushAction>(settings, clip, cooldown);
        };
        return CharacterRegistry::Resident{cooldown, [cooldown](float dt)
        {
            cooldown->Update(dt);
        }};
    });
}
}
