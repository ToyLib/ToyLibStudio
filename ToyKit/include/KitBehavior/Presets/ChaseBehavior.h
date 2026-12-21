#pragma once

#include "KitBehavior/Presets/ChaseBehaviorDesc.h"
#include "KitBehavior/CompositeBehavior.h"

namespace toy::kit {

enum class ChaseState { Idle, Chase };

//=============================================================================
// ChaseBehavior
//  視界内かつ停止距離の外にいる対象を追跡する。
//  追跡中は視界から外れても、見失い距離を超えるまでは接近を続ける。
//=============================================================================
class ChaseBehavior : public CompositeBehavior<ChaseState>
{
public:
    using State = ChaseState;

    // 初期状態は Idle。SetTarget で追跡相手を指定し、本体の視界で発見できるようにしておく。
    explicit ChaseBehavior(const ChaseBehaviorDesc& desc);
};

} // namespace toy::kit
