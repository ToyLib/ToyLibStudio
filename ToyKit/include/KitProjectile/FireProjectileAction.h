#pragma once
#include "KitCharacter/AttackAction.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/ColliderComponent.h"

namespace toy::kit {

// 詠唱中に対象が変われば正面へ発射。発射後の寿命管理は所有者へ渡す。
template<class State>
class FireProjectileAction : public MagicAction<State>
{
public:
    std::string Id() const final { return "ToyKit.FireProjectile"; }
    std::string Description() const final { return "飛翔体を発射"; }

protected:
    virtual void Cast() {}
    virtual Vector3 Origin(Character& body) const = 0;
    virtual void Launch(Character&, Vector3, Vector3, const ColliderComponent*) = 0;

private:
    uint64_t targetId = 0;
    void OnStarted(Character& body) final
    {
        const auto* target = body.GetLockedTarget();
        targetId = Prefab::TargetId(target);
        if (target) FaceTowardPointXZ(body, target->GetCenterPosition());
        Cast();
    }
    void OnActivate(Character& body) final
    {
        const auto origin = Origin(body);
        const auto* target = body.GetLockedTarget();
        if (!targetId || Prefab::TargetId(target) != targetId) target = nullptr;
        auto direction = target ? target->GetCenterPosition() - origin : body.GetForward();
        if (direction.LengthSq() < Math::NearZeroEpsilon) direction = body.GetForward();
        direction.Normalize();
        Launch(body, origin, direction, target);
    }
};
}
