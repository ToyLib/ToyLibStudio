#include "KitGameplay/Interaction.h"
#include "KitPrefab/Prefab.h"
#include <cmath>
#include <limits>
#include <utility>

namespace toy::kit {

void InteractionList::Add(Prefab& target, InteractionDesc desc)
{
    if (!desc.onInteract || !std::isfinite(desc.radius) || desc.radius < 0.f)
    {
        return;
    }
    std::erase_if(mEntries, [](const auto& entry) { return !entry.target.Resolve(); });
    mEntries.push_back({target.GetTargetHandle(), std::move(desc)});
}

const InteractionDesc* InteractionList::Find(const Prefab* player) const
{
    if (!player || !player->IsActive() || player->IsDefeated())
    {
        return nullptr;
    }
    const InteractionDesc* best = nullptr;
    float nearest = std::numeric_limits<float>::infinity();
    for (const auto& [handle, desc] : mEntries)
    {
        const auto* target = handle.Resolve();
        if (!target || !target->IsActive() || target->IsDefeated() || target == player)
        {
            continue;
        }
        const float distanceSq = (target->GetPosition() - player->GetPosition()).LengthSq();
        if (!(distanceSq <= desc.radius * desc.radius && distanceSq < nearest))
        {
            continue;
        }
        if (desc.available && !desc.available())
        {
            continue;
        }
        nearest = distanceSq;
        best = &desc;
    }
    return best;
}

bool InteractionList::TryInteract(const Prefab* player) const
{
    const auto* candidate = Find(player);
    if (!candidate)
    {
        return false;
    }
    // 実行中に別の対象が登録されてもコールバックを保持する。
    auto action = candidate->onInteract;
    action();
    return true;
}

} // namespace toy::kit
