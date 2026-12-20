#pragma once
#include "KitCharacter/CharacterRuntime.h"
#include "KitGameplay/Cooldown.h"
#include "KitGameplay/ResourcePool.h"

namespace toy::kit::runtime {

// Share one pool and one cooldown across any set of skills.
struct AbilityResource
{
    ResourcePool pool;
    Cooldown cooldown;

    bool TryUse(float cost, float seconds, auto start)
    {
        auto remaining = pool;
        if (!cooldown.IsReady() || !std::isfinite(seconds) || seconds < 0 ||
            !remaining.TryConsume(cost) || !start()) return false;
        pool = remaining;
        cooldown.Start(seconds);
        return true;
    }
};

struct AttackSpec
{
    int clip, idle;
    AttackTiming timing;
    bool targetRequired = false;
    AnimFlags flags = AnimFlags::None;
    bool useContextTarget = false;
    bool useStateApproach = false;
};

class AttackAction : public ActionInstance
{
public:
    explicit AttackAction(AttackSpec spec) : attack(spec) {}
    bool TryStart(Character& body, const ActionRequest& request) final
    {
        if (!body.IsMovable() || body.IsDefeated()) return false;
        if (attack.targetRequired && !body.TryLockOnTarget()) return false;
        const auto* target = attack.useContextTarget && request.target ? request.target->GetBodyCollider() : nullptr;
        if (attack.useContextTarget && !target) return false;
        if (attack.useStateApproach)
        {
            const auto& style = request.State().combat;
            if (style.ApproachDistance() > 0)
                attack.timing = AttackTiming{.30f, .55f, style.attackRange, style.ApproachDistance()};
        }
        if (!Begin(body, target)) return false;
        // Actor notifications only mark the frame. Spawn effects on the runtime update.
        activation = body.OnAttackActive().Subscribe([this](const AttackActiveEvent& e) {
            if (e.clipIndex == attack.clip) pending = true;
        });
        OnStarted(body);
        return true;
    }
    ActionStatus Update(Character& body, float) final
    {
        if (pending)
        {
            activation.reset();
            pending = false;
            OnActivate(body);
        }
        return body.IsAttacking() ? ActionStatus::Running : ActionStatus::Completed;
    }
    std::string Finish(Character& body, const ActionRun& run) noexcept final
    {
        activation.reset();
        if (run.status != ActionStatus::Completed && body.IsAttacking())
        {
            body.CancelAttack();
            if (!body.IsDefeated())
            {
                body.SetMovable(true);
                body.PlayAnimation(attack.idle);
            }
        }
        return {};
    }
protected:
    virtual bool Begin(Character& body, const ColliderComponent* target)
    {
        return body.PlayAttack(attack.clip, attack.idle, attack.timing, attack.flags, target);
    }
    virtual void OnStarted(Character&) {}
    virtual void OnActivate(Character&) {}
private:
    AttackSpec attack;
    bool pending = false;
    std::shared_ptr<void> activation;
};

class MagicAction : public AttackAction
{
public:
    MagicAction(AttackSpec spec, AbilityResource& resource, float cost, float cooldown)
        : AttackAction(spec), resource(resource), cost(cost), seconds(cooldown) {}
private:
    bool Begin(Character& body, const ColliderComponent* target) final
    {
        return resource.TryUse(cost, seconds, [&] { return AttackAction::Begin(body, target); });
    }
    AbilityResource& resource;
    float cost, seconds;
};

} // namespace toy::kit::runtime
