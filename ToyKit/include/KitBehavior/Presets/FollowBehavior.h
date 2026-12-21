#pragma once

#include "KitBehavior/CompositeBehavior.h"
#include "KitBehavior/Presets/FollowBehaviorDesc.h"

namespace toy::kit {

enum class FollowState { Idle, Follow, CatchUp };

// 視界によらず追従する。単体では SetTarget、AgentStates の共有情報では SetLeader を使う。
class FollowBehavior : public CompositeBehavior<FollowState>
{
public:
    using State = FollowState;

    explicit FollowBehavior(const FollowBehaviorDesc& desc = {});
};

} // namespace toy::kit
