#pragma once
#include "KitCharacter/CharacterRegistry.h"
#include "KitGameplay/MovementUtil.h"

namespace onitaiji {
namespace rt = toy::kit::runtime;

class InumaruRush final : public rt::ActionInstance
{
    int clip;
    toy::kit::TargetHandle target;
    std::shared_ptr<void> hit;
    float remaining = 0.8f;
    bool landed = false;

public:
    explicit InumaruRush(int run) : clip(run) {}

    bool TryStart(toy::kit::Character& body, const rt::ActionRequest& request) override
    {
        if (!request.target || !request.target->IsActive() || request.target->IsDefeated()) return false;
        target = request.target->GetTargetHandle();
        FaceTowardPointXZ(body, request.target->GetPosition());
        body.PlayAnimation(clip);
        body.SetAttackColliderActive(true, toy::Knockback{true, 8.f, 0.4f});
        hit = body.OnAttackHit().Subscribe([this, &body](const auto&) {
            landed = true;
            body.SetAttackColliderActive(false);
        });
        return true;
    }

    rt::ActionStatus Update(toy::kit::Character& body, float dt) override
    {
        if (landed || remaining <= 0) return rt::ActionStatus::Completed;
        auto* victim = target.Resolve();
        if (!victim || !victim->IsActive() || victim->IsDefeated()) return rt::ActionStatus::Cancelled;
        const auto goal = victim->GetPosition();
        if (GetDistanceXZ(body, goal) <= 1.5f) return rt::ActionStatus::Completed;
        FaceTowardPointXZ(body, goal);
        MoveTowardPointXZ(body, goal, 24.f, std::min(dt, remaining), 1.5f);
        remaining -= dt;
        return rt::ActionStatus::Running;
    }

    std::string Finish(toy::kit::Character& body, const rt::ActionRun&) noexcept override
    {
        hit.reset();
        body.SetAttackColliderActive(false);
        return {};
    }
};

inline void RegisterInumaruRush(rt::CharacterRegistry& registry)
{
    rt::ActionSpec rush{"OniTaiji.InumaruRush", "突進して最初に命中した相手を吹き飛ばす", {}};
    rush.policy = {{"Movement", "UpperBody"}, 1, false, false, true, 0.8f};
    rush.catalogOngoing = true;
    registry.RegisterAction(std::move(rush));
    registry.binders.emplace_back([](auto& bindings, auto*, auto&, const auto& data) {
        bindings.actions.at("OniTaiji.InumaruRush").create = [clip = data.motions.chase] {
            return std::make_unique<InumaruRush>(clip);
        };
        return rt::CharacterRegistry::Resident{};
    });
}
} // namespace onitaiji
