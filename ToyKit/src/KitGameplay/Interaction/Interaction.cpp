#include "KitGameplay/Interaction/Interaction.h"
#include "KitGameplay/Interaction/InteractionSpec.h"
#include <stdexcept>
#include "KitWorld/Prefab/Prefab.h"
#include <cmath>
#include <limits>
#include <utility>

namespace toy::kit {

InteractionSpec InteractionSpec::Create(InteractionKind kind, std::string prompt, std::string itemId)
{
    InteractionSpec spec;
    spec.prompt = std::move(prompt);
    if (kind == InteractionKind::Collect)
    {
        spec.signal = Events::Item::Collected;
        spec.itemId = std::move(itemId);
    }
    else if (!itemId.empty())
    {
        throw std::invalid_argument("Talk does not accept an item ID");
    }
    return spec;
}

void InteractionSpec::Validate() const
{
    if (!std::isfinite(radius) || radius <= 0 || prompt.empty()
        || (IsCollect() ? itemId.find_first_not_of(" \t\r\n") == std::string::npos
                        : signal != Events::Interaction::Activated || !itemId.empty()))
    {
        throw std::invalid_argument("Invalid interaction conditions or signal");
    }
}

void InteractionSpec::ValidateCollect() const
{
    Validate();
    if (!IsCollect())
    {
        throw std::invalid_argument("Expected Item.Collected on static object");
    }
}

void InteractionList::Add(Prefab& target, InteractionDesc desc)
{
    if (!desc.onInteract || !std::isfinite(desc.radius) || desc.radius < 0.f)
    {
        return;
    }
    std::erase_if(mEntries, [](const auto& entry) { return !entry.target.Resolve(); });
    mEntries.push_back({mNextId++, target.GetTargetHandle(), std::move(desc)});
}

const InteractionDesc* InteractionList::Find(const Prefab* player) const
{
    const auto* entry = Select(player);
    return entry ? &entry->desc : nullptr;
}

const InteractionDesc* InteractionList::Hint(const Prefab* player)
{
    const auto* entry = Select(player);
    mHint = entry ? entry->id : 0;
    return entry ? &entry->desc : nullptr;
}

const InteractionList::Entry* InteractionList::Select(const Prefab* player) const
{
    if (!player || !player->IsActive() || player->IsDefeated())
    {
        return nullptr;
    }
    const Entry* best = nullptr;
    float nearest = std::numeric_limits<float>::infinity();
    for (const auto& entry : mEntries)
    {
        const auto& [id, handle, desc] = entry;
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
        best = &entry;
    }
    return best;
}

bool InteractionList::TryInteract(const Prefab* player) const
{
    const auto* candidate = Select(player);
    if (!candidate || (mHint && mHint != candidate->id))
    {
        return false;
    }
    // 実行中に別の対象が登録されてもコールバックを保持する。
    auto action = candidate->desc.onInteract;
    action();
    return true;
}

} // namespace toy::kit
