#pragma once

#include "KitScene/Layout/SceneLayoutDesc.h"
#include <functional>
#include <map>
#include <optional>
#include <utility>

namespace toy::kit
{
// シーンの配置を参戦時まで保留する。同じキャラクター定義の複数配置を targetId で区別する。
class PartyDeployment
{
public:
    using Spawn = std::function<void(const PlacementDesc&)>;

    bool Reserve(const PlacementDesc& placement, Spawn spawn)
    {
        if (placement.targetId.empty() || !spawn)
        {
            return false;
        }
        return mSlots.try_emplace(placement.targetId, Slot{placement, std::move(spawn)}).second;
    }

    bool Pending(const std::string& id) const
    {
        const auto it = mSlots.find(id);
        return it != mSlots.end() && !it->second.deployed;
    }

    bool Deploy(const std::string& id, std::optional<Vector3> position = std::nullopt)
    {
        auto it = mSlots.find(id);
        if (it == mSlots.end() || it->second.deployed)
        {
            return false;
        }
        auto& slot = it->second;
        auto placement = slot.placement;
        if (position)
        {
            placement.position = *position;
        }
        slot.deployed = true;
        slot.spawn(placement);
        return true;
    }

    // 初回の演出用座標は使わず、元の配置で復帰させる。
    template<class IsDefeated, class OnRespawn>
    void RestoreDefeated(IsDefeated isDefeated, OnRespawn onRespawn) const
    {
        for (const auto& [id, slot] : mSlots)
        {
            if (slot.deployed && isDefeated(id))
            {
                slot.spawn(slot.placement);
                onRespawn(id);
            }
        }
    }

    void Clear() { mSlots.clear(); }

private:
    struct Slot
    {
        PlacementDesc placement;
        Spawn spawn;
        bool deployed{};
    };

    std::map<std::string, Slot> mSlots;
};
}
