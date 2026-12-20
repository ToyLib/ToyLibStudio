#pragma once
#include "Physics/ColliderFlags.h"
#include <vector>

namespace toy {
enum class Response { Overlap, PushXZ, PushXYZ };

struct CollisionRule
{
    ColliderFilter mover, target;
    Response response;
    bool afterMovement;
};

// コライダーの属性に基づき、組み合わせごとに必要な衝突処理を判定する。
class CollisionRules
{
public:
    // 押し戻す側を先に指定する。登録順が解決順になる。
    void Add(ColliderFilter mover, ColliderFilter target, Response response, bool afterMovement = false)
    {
        mRules.push_back({mover, target, response, afterMovement});
    }

    void Add(uint32_t mover, uint32_t target, Response response, bool afterMovement = false)
    {
        Add(ColliderFilter{.allOf = mover}, ColliderFilter{.allOf = target}, response, afterMovement);
    }

    static CollisionRules Defaults()
    {
        CollisionRules rules;
        rules.Add(C_PLAYER_TEAM, C_WALL, Response::PushXZ, true);
        rules.Add(C_ENEMY_TEAM, C_WALL, Response::PushXZ);
        // チーム間の接触は HitBox と HurtBox の組み合わせも含む。
        rules.Add(C_PLAYER_TEAM, C_ENEMY_TEAM, Response::Overlap);
        return rules;
    }

    const auto& Entries() const { return mRules; }

private:
    std::vector<CollisionRule> mRules;
};
} // namespace toy
