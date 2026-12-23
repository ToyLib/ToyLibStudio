#pragma once

#include "KitPrefab/Prefab.h"
#include "Physics/ColliderFlags.h"

namespace toy::kit {

enum class TargetPolicy { Nearest, LowestHp };
inline constexpr const char* TargetPolicyNames[] = {"Nearest", "LowestHp"};

//=============================================================================
// TargetSelector
//  センサーの検出結果から、必要なフラグをすべて持つ有効な相手を選ぶ。
//  maxDistance はセンサーの検出範囲をさらに絞り込む上限。
//=============================================================================
struct TargetSelector
{
    uint32_t requiredFlags { toy::C_ENEMY_TEAM | toy::C_HURTBOX };
    float maxDistance      { Math::Infinity };
    TargetPolicy policy    { TargetPolicy::Nearest };

    // current が候補に残っていれば優先する。毎回選び直す場合は current を省略する。
    // 条件を満たす相手がいなければ、Resolve() が nullptr になる空のハンドルを返す。
    TargetHandle Select(const Prefab& observer, TargetHandle current = {}) const;
};

namespace character {
TargetHandle SelectPlayerTeamTarget(const Prefab& observer, TargetHandle current = {},
                                    TargetPolicy policy = TargetPolicy::Nearest);
}
} // namespace toy::kit
