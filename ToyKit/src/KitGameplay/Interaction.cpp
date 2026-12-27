#include "KitGameplay/Interaction.h"
#include "KitGameplay/InteractionSpec.h"
#include <stdexcept>
#include "KitPrefab/Prefab.h"
#include <cmath>
#include <limits>
#include <utility>

namespace toy::kit {

void InteractionSpec::Validate() const
{
    if (!std::isfinite(radius) || radius <= 0 || prompt.empty() || talk.playerRole.empty()
        || (enabled && talk.scenario.empty()))
        throw std::invalid_argument("Invalid Talk interaction conditions or roles");
}

std::optional<InteractionSpec> ResolveInteraction(const InteractionSpec& base,
    const InteractionOverride* change, const std::string& targetId)
{
    base.Validate();
    if (!(change ? change->enabled : base.enabled)) return std::nullopt;
    auto result = base;
    result.enabled = true;
    if (change && !change->scenario.empty()) result.talk.scenario = change->scenario;
    result.Validate();
    if (targetId.empty() || targetId == result.talk.playerRole)
        throw std::invalid_argument("Talk requires distinct player and NPC roles: " + targetId);
    return result;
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
