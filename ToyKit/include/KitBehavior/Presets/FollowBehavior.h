#pragma once

#include "KitBehavior/CompositeBehavior.h"
#include "KitBehavior/Presets/FollowBehaviorDesc.h"

namespace toy::kit {

enum class FollowState { Idle, Follow, CatchUp };

// 視界によらず追従する。追従先は SetTarget で指定する。
class FollowBehavior : public CompositeBehavior<FollowState>
{
public:
    using State = FollowState;

    explicit FollowBehavior(const FollowBehaviorDesc& desc = {});
};

} // namespace toy::kit
