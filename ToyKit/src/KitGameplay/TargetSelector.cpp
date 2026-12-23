#include "KitGameplay/TargetSelector.h"
#include "Engine/Core/Application.h"
#include "Physics/ColliderComponent.h"
#include "Physics/PhysWorld.h"
#include "KitCharacter/Character.h"
#include <limits>

namespace toy::kit {

TargetHandle character::SelectPlayerTeamTarget(const Prefab& observer, TargetHandle current, TargetPolicy policy)
{
    // センサーのマスクは OR 判定。候補には同じ Collider 上の両フラグを要求する。
    const TargetSelector selector{.requiredFlags = toy::C_PLAYER_TEAM | toy::C_BODY, .policy = policy};
    return selector.Select(observer, current);
}

TargetHandle TargetSelector::Select(const Prefab& observer, TargetHandle current) const
{
    const auto* world = observer.GetApp()->GetPhysWorld();
    if (!world || !observer.IsActive())
    {
        return {};
    }
    const auto* previous = current.Resolve();
    Prefab* best = nullptr;
    long long bestHp = std::numeric_limits<long long>::max();
    float bestDistance = maxDistance;
    for (const auto& hit : observer.GetSensorHits())
    {
        if (hit.dist > maxDistance)
        {
            continue;
        }
        const auto* col = world->ResolveViewHit(hit);
        if (!col || (col->GetFlags() & requiredFlags) != requiredFlags)
        {
            continue;
        }

        auto* candidate = Prefab::FromActor(col->GetOwner());
        if (!candidate || candidate == &observer || !candidate->IsActive() || candidate->IsDefeated())
        {
            continue;
        }
        // 現在の対象を優先する。先に見つかった候補のほうが近くても切り替えない。
        if (candidate == previous)
        {
            return current;
        }
        // HP 未設定の相手は最後に選ぶ。同じ HP なら近い方を優先する。
        long long hp = std::numeric_limits<long long>::max();
        if (policy == TargetPolicy::LowestHp)
        {
            const auto* body = dynamic_cast<const Character*>(candidate);
            if (const auto status = body ? body->GetStatus() : std::nullopt)
            {
                hp = status->hp;
            }
        }
        if (!best || hp < bestHp || (hp == bestHp && hit.dist < bestDistance))
        {
            best = candidate;
            bestHp = hp;
            bestDistance = hit.dist;
        }
    }
    return best ? best->GetTargetHandle() : TargetHandle{};
}

} // namespace toy::kit
