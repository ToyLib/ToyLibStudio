#pragma once

#include "KitWorld/Prefab/Prefab.h"
#include <algorithm>
#include <span>
#include <vector>

namespace toy::kit
{
// 補充やフェーズ越しの生存者がある群れを追跡する。個体の所有権は生成元に残す。
class EnemyWave
{
public:
    bool Track(const Prefab& enemy)
    {
        const auto handle = enemy.GetTargetHandle();
        if (mCleared || !Alive(handle))
        {
            return false;
        }
        std::erase_if(mMembers, [](const TargetHandle& member)
        {
            return !Alive(member);
        });
        if (std::ranges::any_of(mMembers, [&](const TargetHandle& member)
        {
            return member.InstanceId() == handle.InstanceId();
        }))
        {
            return false;
        }
        mMembers.push_back(handle);
        return true;
    }

    std::span<const TargetHandle> Members() const { return mMembers; }

    int Remaining() const
    {
        return static_cast<int>(std::ranges::count_if(mMembers, Alive));
    }

    // 補充終了後に呼ぶ。未出現のまま勝利せず、全滅通知は一度だけ返す。
    bool TryClear()
    {
        if (mCleared || mMembers.empty() || Remaining() != 0)
        {
            return false;
        }
        mCleared = true;
        return true;
    }

    void Reset()
    {
        mMembers.clear();
        mCleared = false;
    }

private:
    static bool Alive(const TargetHandle& handle)
    {
        const auto* enemy = handle.Resolve();
        return enemy && !enemy->IsDefeated();
    }

    std::vector<TargetHandle> mMembers;
    bool mCleared{};
};
}
