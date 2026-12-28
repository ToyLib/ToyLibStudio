#pragma once

#include "Engine/Core/Component.h"
#include "Physics/PhysWorld.h"
#include "Utils/MathUtil.h"

#include <span>
#include <vector>

namespace toy {

//=============================================================================
// SensorComponent
//  所有する Actor の位置と前方を基準に、毎回の更新で視界内の候補を取得する。
//  自分自身は検索から除外し、近距離と通常範囲の遮蔽条件を個別に指定できる。
//=============================================================================
class SensorComponent : public Component
{
public:
    struct Desc
    {
        float    fovRad{Math::ToRadians(60.0f)};
        float    maxDist{30.0f};
        ColliderFilter filter{.anyOf = C_ENEMY_TEAM | C_HURTBOX};
        uint32_t losBlock{C_WALL | C_GROUND};
        bool     requireLOS{};
        
        float    nearOverrideDist{4.0f};
        bool     nearOverrideRequireLOS{};
    };

    SensorComponent(Actor* owner, int order = 5);
    SensorComponent(Actor* owner, const Desc& d, int order = 5);

    void OnUpdate(float dt) override;
    const Desc& GetDesc() const { return mDesc; }

    // 次の Update またはセンサー破棄まで有効。対象は使用時に PhysWorld::ResolveViewHit で確認する。
    std::span<const ViewQueryHit> GetHits() const { return mHits; }

private:
    Desc mDesc{};
    std::vector<ViewQueryHit> mHits;
};

} // namespace toy
