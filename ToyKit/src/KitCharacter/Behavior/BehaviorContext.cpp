#include "KitCharacter/Behavior/CharacterBehavior.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {
namespace {
Prefab* ActiveTarget(const TargetHandle& handle)
{
    auto* target = handle.Resolve();
    return target && target->IsActive() && !target->IsDefeated() ? target : nullptr;
}
}

bool BehaviorContext::HasTarget() const
{
    return ActiveTarget(target) != nullptr;
}

std::uint64_t BehaviorContext::TargetAttackId() const
{
    const auto* other = dynamic_cast<const Character*>(ActiveTarget(target));
    return other ? other->AttackId() : 0;
}

bool BehaviorContext::TargetAttackActive() const
{
    const auto* other = dynamic_cast<const Character*>(ActiveTarget(target));
    return other && other->IsAttackColliderActive();
}

bool BehaviorContext::TargetFacingMe() const
{
    const auto* other = dynamic_cast<const Character*>(ActiveTarget(target));
    if (!other)
    {
        return false;
    }
    auto direction = body.GetPosition() - other->GetPosition();
    direction.y = 0;
    return Vector3::Dot(other->GetForward(), direction) > 0;
}

bool BehaviorContext::CanSee() const
{
    const auto* other = ActiveTarget(target);
    return other && body.CanSee(*other);
}

std::optional<float> BehaviorContext::Distance() const
{
    if (const auto* other = ActiveTarget(target))
    {
        return GetDistanceXZ(body, other->GetPosition());
    }
    return std::nullopt;
}

std::optional<float> BehaviorContext::TargetHomeDistance() const
{
    if (const auto* other = ActiveTarget(target))
    {
        return GetDistanceXZ(*other, home);
    }
    return std::nullopt;
}

float BehaviorContext::OffsetDistance(float x, float z) const
{
    return GetDistanceXZ(body, home + Vector3(x, 0, z));
}

std::optional<float> BehaviorContext::Trait(const std::string& key) const
{
    if (const auto it = traits.find(key); it != traits.end())
    {
        return it->second;
    }
    // HP を持たない個体だけは未設定を許す。キーの誤記は見逃さない。
    if (key == "healthRatio")
    {
        return std::nullopt;
    }
    throw std::out_of_range("Unknown character trait " + key);
}

const ActionSpec* BehaviorContext::Describe(const std::string& id) const
{
    if (std::ranges::find(allowed, id) == allowed.end())
    {
        return nullptr;
    }
    const auto it = controller.actions.find(id);
    return it == controller.actions.end() ? nullptr : &it->second;
}
}
